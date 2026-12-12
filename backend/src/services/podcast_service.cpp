#include "services/podcast_service.hpp"

#include <fstream>
#include <iterator>
#include <utility>

#include "audio/episode.hpp"
#include "audio/wav_writer.hpp"
#include "domain/voice.hpp"
#include "services/podcast_events.hpp"
#include "services/podcast_validator.hpp"
#include "util/ids.hpp"

namespace podclass::services {

PodcastService::PodcastService(std::shared_ptr<storage::IPodcastRepository> repository,
                               std::shared_ptr<providers::ILLMProvider> llm, PodcastServiceOptions options,
                               PodcastRenderDeps render)
    : repository_(std::move(repository)),
      engine_(std::move(llm)),
      render_(std::move(render)),
      pool_(options.workers, options.max_queued),
      render_pool_(1, 4) {}

PodcastService::~PodcastService() { shutdown(); }

Result<std::string> PodcastService::start(const PodcastRequest& request) {
    if (auto valid = PodcastEngine::validate_request(request.notes, request.options); !valid) return valid.error();
    auto voices = assign_host_voices(request.options.language, request.options.host_count, request.voices);
    if (!voices) return voices.error();

    const std::string id = util::new_podcast_id();
    // Voices are chosen now and stored, so changing the voice library later cannot change an old episode.
    if (auto created = repository_->create_podcast(
            {id, request.options.language, request.options.host_count, request.options.target_minutes, *voices});
        !created) {
        return created.error();
    }
    auto submitted = pool_.submit(id, [this, id, request](std::stop_token token) { run(id, request, token); });
    if (!submitted) {
        (void)repository_->remove_podcast(id);  // never leave a "generating" row nobody will run
        return submitted.error();
    }
    return id;
}

Result<void> PodcastService::cancel(const std::string& id) {
    if (auto record = repository_->get_podcast(id); !record) {
        return record.error();
    } else if (record->status != storage::PodcastStatus::Generating) {
        return Error{ErrorCode::Conflict, "the podcast has already finished"};
    }
    if (!pool_.cancel(id)) return Error{ErrorCode::Conflict, "the podcast has already finished"};
    return ok();
}

Result<void> PodcastService::edit_script(const std::string& id, std::string_view script_json) {
    auto record = repository_->get_podcast(id);
    if (!record) return record.error();
    if (record->status != storage::PodcastStatus::Ready) return Error{ErrorCode::Conflict, "only a finished script can be edited"};
    auto script = parse_script(script_json, record->host_count, record->language);
    if (!script) return script.error();
    return repository_->replace_script(id, *script);
}

Result<HostVoices> PodcastService::change_voices(const std::string& id, const HostVoices& requested) {
    auto record = repository_->get_podcast(id);
    if (!record) return record.error();
    if (record->status != storage::PodcastStatus::Ready) return Error{ErrorCode::Conflict, "voices can be changed once the script is ready"};
    HostVoices wanted = record->voices;
    if (!requested.presenter.empty()) wanted.presenter = requested.presenter;
    if (!requested.expert.empty()) wanted.expert = requested.expert;
    if (!requested.student.empty()) wanted.student = requested.student;
    auto checked = assign_host_voices(record->language, record->host_count, wanted);
    if (!checked) return checked.error();
    if (auto saved = repository_->set_voices(id, *checked); !saved) return saved.error();
    return checked;
}

Result<int> PodcastService::recover() { return repository_->fail_interrupted_podcasts(); }

void PodcastService::finish_with(const std::string& id, const Error& error) {
    if (error.code == ErrorCode::Cancelled) {
        (void)repository_->finish_podcast(id, storage::PodcastStatus::Cancelled, std::nullopt);
    } else {
        (void)repository_->finish_podcast(id, storage::PodcastStatus::Failed, error);
    }
}

void PodcastService::run(const std::string& id, const PodcastRequest& request, std::stop_token token) {
    if (token.stop_requested()) {  // cancelled while waiting in the queue
        finish_with(id, Error{ErrorCode::Cancelled, "cancelled"});
        return;
    }
    auto generated = engine_.generate(request.notes, request.options, token);
    if (!generated) {
        finish_with(id, generated.error());
        return;
    }
    if (auto saved = repository_->save_generated(id, generated->script); !saved) finish_with(id, saved.error());
}

// ------------------------------------------------------------------ rendering

namespace {

constexpr std::uintmax_t kMaxTurnFileBytes = 32ULL * 1024 * 1024;

// A stored turn file, or nullopt when it is missing or damaged (the turn is then voiced again).
std::optional<audio::Pcm16> load_turn(storage::AudioStore& store, const std::string& hash) {
    auto path = store.path_for(hash, ".wav");
    if (!path) return std::nullopt;
    std::ifstream in(*path, std::ios::binary);
    if (!in) return std::nullopt;
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.empty() || bytes.size() > kMaxTurnFileBytes) return std::nullopt;
    auto pcm = audio::parse_pcm16_wav(bytes);
    if (!pcm) return std::nullopt;
    return std::move(*pcm);
}

}  // namespace

bool PodcastService::can_render(std::string_view language) const noexcept {
    return render_.tts && render_.audio && render_.tts->can_speak(language);
}

void PodcastService::publish(const std::string& id, std::string type, std::string data, bool terminal) {
    if (render_.hub) render_.hub->publish(id, std::move(type), std::move(data), terminal);
}

Result<void> PodcastService::render(const std::string& id) {
    auto record = repository_->get_podcast(id);
    if (!record) return record.error();
    if (record->status != storage::PodcastStatus::Ready) return Error{ErrorCode::Conflict, "the script is not ready yet"};
    if (!can_render(record->language)) {
        return Error{ErrorCode::InvalidArgument, "this server has no voice for this language"};
    }
    if (auto begun = repository_->begin_render(id); !begun) return begun.error();
    if (render_.hub) {  // a new render starts a new event stream
        render_.hub->forget(id);
        render_.hub->open(id);
    }
    auto submitted = render_pool_.submit("render:" + id, [this, id](std::stop_token token) { run_render(id, token); });
    if (!submitted) {
        (void)repository_->finish_render(id, storage::RenderStatus::Failed, "", 0, submitted.error());
        if (render_.hub) render_.hub->forget(id);
        return submitted.error();
    }
    return ok();
}

Result<void> PodcastService::cancel_render(const std::string& id) {
    auto record = repository_->get_podcast(id);
    if (!record) return record.error();
    if (record->render != storage::RenderStatus::Rendering || !render_pool_.cancel("render:" + id)) {
        return Error{ErrorCode::Conflict, "the episode is not being voiced"};
    }
    return ok();
}

void PodcastService::finish_render_with(const std::string& id, const Error& error) {
    if (error.code == ErrorCode::Cancelled) {
        if (repository_->finish_render(id, storage::RenderStatus::Cancelled, "", 0, std::nullopt)) {
            publish(id, "podcast.cancelled", podcast_cancelled_event_data(), true);
        }
    } else if (repository_->finish_render(id, storage::RenderStatus::Failed, "", 0, error)) {
        publish(id, "podcast.failed", podcast_failed_event_data(std::string(to_string(error.code)), error.message), true);
    }
}

void PodcastService::run_render(const std::string& id, std::stop_token token) {
    const Error cancelled{ErrorCode::Cancelled, "cancelled"};
    if (token.stop_requested()) return finish_render_with(id, cancelled);
    auto record = repository_->get_podcast(id);
    if (!record) return finish_render_with(id, record.error());

    audio::EpisodeBuilder episode;
    for (std::size_t i = 0; i < record->turns.size(); ++i) {
        if (token.stop_requested()) return finish_render_with(id, cancelled);
        const auto& turn = record->turns[i];
        storage::TurnAudio voiced = record->audio[i];
        std::optional<audio::Pcm16> pcm;
        bool reused = false;
        if (!voiced.hash.empty()) {  // an unchanged turn from an earlier render
            pcm = load_turn(*render_.audio, voiced.hash);
            reused = pcm.has_value();
        }
        if (!pcm) {
            const auto* voice = VoiceLibrary::find(record->voices.for_role(turn.speaker));
            if (voice == nullptr) return finish_render_with(id, Error{ErrorCode::InvalidArgument, "a host's voice no longer exists"});
            providers::TtsRequest speech;
            speech.text = turn.text;
            speech.language = record->language;
            speech.speaker_id = voice->speaker_id;
            speech.speed = voice->default_speed;
            auto clip = render_.tts->synthesize(speech, token);
            if (!clip) return finish_render_with(id, clip.error());
            auto wav = audio::encode_wav_pcm16(*clip);
            if (!wav) return finish_render_with(id, wav.error());
            auto stored = render_.audio->put(*wav, ".wav");
            if (!stored) return finish_render_with(id, stored.error());
            auto parsed = audio::parse_pcm16_wav(*wav);
            if (!parsed) return finish_render_with(id, parsed.error());
            voiced = {stored->hash, static_cast<int>(clip->duration_seconds() * 1000.0)};
            pcm = std::move(*parsed);
            if (auto saved = repository_->set_turn_audio(id, static_cast<int>(i), voiced); !saved) return finish_render_with(id, saved.error());
        }
        if (auto added = episode.add(*pcm); !added) return finish_render_with(id, added.error());
        publish(id, "podcast.turn.ready", podcast_turn_event_data(static_cast<int>(i), turn.speaker, voiced, reused));
    }

    auto wav = episode.finish();
    if (!wav) return finish_render_with(id, wav.error());
    auto stored = render_.audio->put(*wav, ".wav");
    if (!stored) return finish_render_with(id, stored.error());
    const auto duration_ms = static_cast<int>(episode.duration_seconds() * 1000.0);
    if (repository_->finish_render(id, storage::RenderStatus::Done, stored->hash, duration_ms, std::nullopt)) {
        publish(id, "podcast.rendered", podcast_rendered_event_data(stored->hash, duration_ms, static_cast<int>(record->turns.size())), true);
    }
}

}  // namespace podclass::services
