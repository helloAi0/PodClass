#include "services/event_hub.hpp"

#include <algorithm>

namespace podclass::services {

void EventHub::open(const std::string& lesson_id) {
    const std::lock_guard lock(mutex_);
    streams_.try_emplace(lesson_id);
}

void EventHub::forget(const std::string& lesson_id) {
    {
        const std::lock_guard lock(mutex_);
        streams_.erase(lesson_id);
        finished_order_.erase(
            std::remove(finished_order_.begin(), finished_order_.end(), lesson_id),
            finished_order_.end());
    }
    changed_.notify_all();
}

void EventHub::publish(const std::string& lesson_id, std::string type, std::string data,
                       bool terminal) {
    {
        const std::lock_guard lock(mutex_);
        const auto it = streams_.find(lesson_id);
        if (it == streams_.end() || it->second.closed) {
            return;
        }
        Stream& stream = it->second;
        LessonEvent event;
        event.id = static_cast<int>(stream.events.size()) + 1;
        event.type = std::move(type);
        event.data = std::move(data);
        event.terminal = terminal;
        stream.events.push_back(std::move(event));
        if (terminal) {
            stream.closed = true;
            finished_order_.push_back(lesson_id);
            while (finished_order_.size() > retain_finished_) {
                streams_.erase(finished_order_.front());
                finished_order_.pop_front();
            }
        }
    }
    changed_.notify_all();
}

EventHub::Batch EventHub::wait_after(const std::string& lesson_id, int after,
                                     std::chrono::milliseconds timeout, std::stop_token token) {
    std::unique_lock lock(mutex_);
    const auto ready = [&] {
        const auto it = streams_.find(lesson_id);
        if (it == streams_.end()) {
            return true;  // unknown: let the caller decide (database replay)
        }
        return it->second.closed || static_cast<int>(it->second.events.size()) > after;
    };
    (void)changed_.wait_for(lock, token, timeout, ready);

    Batch batch;
    const auto it = streams_.find(lesson_id);
    if (it == streams_.end()) {
        return batch;
    }
    batch.known = true;
    batch.closed = it->second.closed;
    for (const auto& event : it->second.events) {
        if (event.id > after) {
            batch.events.push_back(event);
        }
    }
    return batch;
}

}  // namespace podclass::services
