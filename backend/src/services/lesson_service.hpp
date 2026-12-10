// lesson_service.hpp - runs the whole pipeline in the background and records it:
//
//   POST -> start() -> row "generating" -> [worker] notes -> Lesson -> per segment:
//        voice -> WAV -> AudioStore (hash) -> repository -> finish(completed|failed|cancelled)
//
// start() returns as soon as the job is queued; the caller polls GET (or listens to SSE) for
// progress.
#pragma once

#include <memory>
#include <string>

#include "domain/result.hpp"
#include "jobs/job_pool.hpp"
#include "providers/tts_engine.hpp"
#include "services/event_hub.hpp"
#include "services/explanation_engine.hpp"
#include "storage/audio_store.hpp"
#include "storage/lesson_repository.hpp"

namespace podclass::services {

struct LessonRequest {
    std::string notes;
    std::string language = "en";
    std::string level = "undergraduate";
    std::string voice;  // persona id from the voice library; empty = the language's default
};

struct LessonServiceOptions {
    std::size_t workers = 2;      // lessons generated at once
    std::size_t max_queued = 16;  // waiting lessons before "busy"
};

class LessonService {
public:
    // `tts` may be null: lessons are then text-only (segments without audio).
    LessonService(std::shared_ptr<storage::ILessonRepository> repository,
                  std::shared_ptr<storage::AudioStore> audio_store,
                  std::shared_ptr<providers::ILLMProvider> llm,
                  std::shared_ptr<providers::ITTSEngine> tts, LessonServiceOptions options,
                  std::shared_ptr<EventHub> events = nullptr);
    ~LessonService();  // stops and joins the workers first

    // Validates, stores a "generating" row, queues the job, returns the lesson id.
    // InvalidArgument (bad input, nothing stored), RateLimited (queue full; the
    // row is removed again), Cancelled (shutting down).
    [[nodiscard]] Result<std::string> start(const LessonRequest& request);

    // Asks a queued or running lesson to stop; it ends as "cancelled".
    // NotFound: no such lesson. Conflict: it has already finished.
    [[nodiscard]] Result<void> cancel(const std::string& id);

    // Call once at startup: lessons left "generating" by a crash become "failed".
    [[nodiscard]] Result<int> recover();

    // Cancels everything in flight and joins the workers (they record "cancelled").
    // The destructor does this too; call it earlier when other objects still hold
    // a reference to the service.
    void shutdown() { pool_.shutdown(); }

    [[nodiscard]] bool has_voice() const noexcept { return tts_ != nullptr; }

private:
    void run(const std::string& id, const LessonRequest& request, std::stop_token token);
    void finish_with(const std::string& id, const Error& error);
    void publish(const std::string& id, std::string type, std::string data, bool terminal = false);

    std::shared_ptr<storage::ILessonRepository> repository_;
    std::shared_ptr<storage::AudioStore> audio_store_;
    ExplanationEngine engine_;
    std::shared_ptr<providers::ITTSEngine> tts_;
    std::shared_ptr<EventHub> events_;  // may be null (no live streaming)
    jobs::JobPool pool_;                // declared last: destroyed (and joined) first
};

}  // namespace podclass::services
