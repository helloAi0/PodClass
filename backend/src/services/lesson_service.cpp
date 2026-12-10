#include "services/lesson_service.hpp"

#include "domain/voice.hpp"

#include "audio/wav_writer.hpp"
#include "services/lesson_events.hpp"
#include "util/ids.hpp"

namespace podclass::services {

LessonService::LessonService(std::shared_ptr<storage::ILessonRepository> repository,
                             std::shared_ptr<storage::AudioStore> audio_store,
                             std::shared_ptr<providers::ILLMProvider> llm,
                             std::shared_ptr<providers::ITTSEngine> tts,
                             LessonServiceOptions options, std::shared_ptr<EventHub> events)
    : repository_(std::move(repository)),
      audio_store_(std::move(audio_store)),
      engine_(std::move(llm)),
      tts_(std::move(tts)),
      events_(std::move(events)),
      pool_(options.workers, options.max_queued) {}

LessonService::~LessonService() {
    pool_.shutdown();
}

Result<std::string> LessonService::start(const LessonRequest& request) {
    if (auto valid =
            ExplanationEngine::validate_request(request.notes, {request.language, request.level});
        !valid) {
        return valid.error();
    }
    const std::string id = util::new_lesson_id();
    // The voice is chosen now and stored, so a later change of the library cannot change an old lesson.
    const Voice* chosen = VoiceLibrary::resolve(request.voice, request.language);
    if (chosen == nullptr) {
        return Error{ErrorCode::InvalidArgument,
                     request.voice.empty() ? "there is no voice for language '" + request.language + "'"
                                           : "voice '" + request.voice + "' does not exist or does not speak '" +
                                                 request.language + "'"};
    }
    if (auto created = repository_->create({id, request.language, request.level, std::string(chosen->id)});
        !created) {
        return created.error();
    }
    if (events_) {
        events_->open(id);
    }
    auto submitted =
        pool_.submit(id, [this, id, request](std::stop_token token) { run(id, request, token); });
    if (!submitted) {
        if (events_) {
            events_->forget(id);
        }
        (void)repository_->remove(id);  // never leave a "generating" row nobody will run
        return submitted.error();
    }
    return id;
}

Result<void> LessonService::cancel(const std::string& id) {
    if (auto record = repository_->get(id); !record) {
        return record.error();
    } else if (record->status != storage::LessonStatus::Generating) {
        return Error{ErrorCode::Conflict, "the lesson has already finished"};
    }
    if (!pool_.cancel(id)) {
        return Error{ErrorCode::Conflict, "the lesson has already finished"};
    }
    return ok();
}

Result<int> LessonService::recover() {
    return repository_->fail_interrupted();
}

void LessonService::publish(const std::string& id, std::string type, std::string data,
                            bool terminal) {
    if (events_) {
        events_->publish(id, std::move(type), std::move(data), terminal);
    }
}

// The terminal event is published only if finish() won: a lesson that already
// finished (say, completed just before a late cancel) must not announce twice.
void LessonService::finish_with(const std::string& id, const Error& error) {
    if (error.code == ErrorCode::Cancelled) {
        if (repository_->finish(id, storage::LessonStatus::Cancelled, std::nullopt)) {
            publish(id, "lesson.cancelled", cancelled_event_data(), true);
        }
    } else if (repository_->finish(id, storage::LessonStatus::Failed, error)) {
        publish(id, "lesson.failed",
                failed_event_data(std::string(to_string(error.code)), error.message), true);
    }
}

void LessonService::run(const std::string& id, const LessonRequest& request,
                        std::stop_token token) {
    if (token.stop_requested()) {  // cancelled while waiting in the queue
        finish_with(id, Error{ErrorCode::Cancelled, "cancelled"});
        return;
    }
    auto generated = engine_.generate(request.notes, {request.language, request.level}, token);
    if (!generated) {
        finish_with(id, generated.error());
        return;
    }
    const Lesson& lesson = generated->lesson;
    if (auto titled = repository_->set_title(id, lesson.title); !titled) {
        finish_with(id, titled.error());
        return;
    }
    if (!lesson.title.empty()) {
        publish(id, "lesson.title", title_event_data(lesson.title));
    }

    bool voice_usable = tts_ != nullptr;
    for (std::size_t i = 0; i < lesson.segments.size(); ++i) {
        if (token.stop_requested()) {
            finish_with(id, Error{ErrorCode::Cancelled, "cancelled"});
            return;
        }
        const Segment& segment = lesson.segments[i];
        storage::StoredSegment stored;
        stored.index = static_cast<int>(i);
        stored.kind = segment.kind;
        stored.display_text = segment.display_text;
        stored.spoken_text = segment.spoken_text;

        if (voice_usable) {
            providers::TtsRequest speech;
            speech.text = segment.spoken_text;
            speech.language = request.language;
            if (const auto* v = VoiceLibrary::resolve(request.voice, request.language)) {  // the chosen persona
                speech.speaker_id = v->speaker_id;
                speech.speed = v->default_speed;
            }
            auto clip = tts_->synthesize(speech, token);
            if (!clip && clip.error().code == ErrorCode::InvalidArgument) {
                // No installed voice for this language (e.g. Hindi before Phase 6):
                // keep the lesson, as text only, rather than throw the work away.
                voice_usable = false;
            } else if (!clip) {
                finish_with(id, clip.error());
                return;
            } else {
                auto wav = audio::encode_wav_pcm16(*clip);
                if (!wav) {
                    finish_with(id, wav.error());
                    return;
                }
                auto put = audio_store_->put(*wav, ".wav");
                if (!put) {
                    finish_with(id, put.error());
                    return;
                }
                stored.audio_hash = put->hash;
                stored.duration_ms = static_cast<int>(clip->duration_seconds() * 1000.0);
            }
        }
        if (auto added = repository_->add_segment(id, stored); !added) {
            finish_with(id, added.error());
            return;
        }
        publish(id, "segment.ready", segment_event_data(stored));
    }
    if (repository_->finish(id, storage::LessonStatus::Completed, std::nullopt)) {
        publish(id, "lesson.completed",
                completed_event_data(lesson.title, static_cast<int>(lesson.segments.size())), true);
    }
}

}  // namespace podclass::services
