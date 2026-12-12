#include "services/podcast_service.hpp"

#include <utility>

#include "services/podcast_validator.hpp"
#include "util/ids.hpp"

namespace podclass::services {

PodcastService::PodcastService(std::shared_ptr<storage::IPodcastRepository> repository,
                               std::shared_ptr<providers::ILLMProvider> llm, PodcastServiceOptions options)
    : repository_(std::move(repository)), engine_(std::move(llm)), pool_(options.workers, options.max_queued) {}

PodcastService::~PodcastService() { pool_.shutdown(); }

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

}  // namespace podclass::services
