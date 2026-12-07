// event_hub.hpp - in-memory, per-lesson ordered event log with blocking readers.
// The lesson worker publishes ("segment.ready" ...), SSE connections wait for
// the next events. Each event has a per-lesson sequence number (the SSE id) so
// a reconnecting browser can resume with Last-Event-ID.
//
// Memory is bounded: finished streams are kept only for the newest N lessons;
// older ones are replayed from the database instead (services/lesson_events).
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <map>
#include <mutex>
#include <stop_token>
#include <string>
#include <vector>

namespace podclass::services {

struct LessonEvent {
    int id = 0;             // 1, 2, 3 ... within one lesson
    std::string type;       // "lesson.title" | "segment.ready" | "lesson.completed" | ...
    std::string data;       // one-line JSON
    bool terminal = false;  // last event of the lesson
};

class EventHub {
public:
    explicit EventHub(std::size_t retain_finished = 64) : retain_finished_(retain_finished) {}

    // Registers a stream before the lesson's job is queued. No-op if present.
    void open(const std::string& lesson_id);
    // Drops a stream that never started (e.g. the queue refused the job).
    void forget(const std::string& lesson_id);
    // Appends an event (id assigned here). A terminal event closes the stream.
    // Ignored if the stream is unknown or already closed.
    void publish(const std::string& lesson_id, std::string type, std::string data,
                 bool terminal = false);

    struct Batch {
        std::vector<LessonEvent> events;  // all events with id > `after`
        bool known = false;               // false: no such stream in memory
        bool closed = false;              // stream is finished and `events` reaches its end
    };

    // Returns at once if events after `after` exist or the stream is closed;
    // otherwise waits up to `timeout`, or until `token` is stopped.
    [[nodiscard]] Batch wait_after(const std::string& lesson_id, int after,
                                   std::chrono::milliseconds timeout, std::stop_token token);

private:
    struct Stream {
        std::vector<LessonEvent> events;
        bool closed = false;
    };

    std::size_t retain_finished_;
    std::mutex mutex_;
    std::condition_variable_any changed_;
    std::map<std::string, Stream> streams_;
    std::deque<std::string> finished_order_;
};

}  // namespace podclass::services
