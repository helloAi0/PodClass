#include "services/lesson_service.hpp"

#include "audio/wav_writer.hpp"
#include "util/ids.hpp"

namespace podclass::services {

LessonService::LessonService(std::shared_ptr<storage::ILessonRepository> repository,
                             std::shared_ptr<storage::AudioStore> audio_store,
                             std::shared_ptr<providers::ILLMProvider> llm,
                             std::shared_ptr<providers::ITTSEngine> tts,
                             LessonServiceOptions options)
    : repository_(std::move(repository)),
      audio_store_(std::move(audio_store)),
      engine_(std::move(llm)),
      tts_(std::move(tts)),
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
    if (auto created = repository_->create({id, request.language, request.level}); !created) {
        return created.error();
    }
    auto submitted =
        pool_.submit(id, [this, id, request](std::stop_token token) { run(id, request, token); });
    if (!submitted) {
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

void LessonService::finish_with(const std::string& id, const Error& error) {
    if (error.code == ErrorCode::Cancelled) {
        (void)repository_->finish(id, storage::LessonStatus::Cancelled, std::nullopt);
    } else {
        (void)repository_->finish(id, storage::LessonStatus::Failed, error);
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
    }
    (void)repository_->finish(id, storage::LessonStatus::Completed, std::nullopt);
}

}  // namespace podclass::services
