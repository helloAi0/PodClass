// stream_support.hpp - small helpers shared by the Server-Sent Events routes (lessons, podcasts).
#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>

#include "api/api_types.hpp"

namespace podclass::api {

// Last-Event-ID from the header (what browsers send) or ?last_event_id=.
inline int resume_point(const ApiRequest& request) {
    std::string raw = request.header("last-event-id");
    if (raw.empty()) {
        const auto it = request.query.find("last_event_id");
        if (it != request.query.end()) {
            raw = it->second;
        }
    }
    try {
        std::size_t used = 0;
        const int value = std::stoi(raw, &used);
        return used == raw.size() && value > 0 ? value : 0;
    } catch (const std::exception&) {
        return 0;
    }
}

// Counts open streams; the slot is released when the stream ends.
struct StreamSlot {
    std::shared_ptr<std::atomic<std::size_t>> count;
    StreamSlot(std::shared_ptr<std::atomic<std::size_t>> c, std::size_t max) : count(std::move(c)) {
        if (count->fetch_add(1) >= max) {
            count->fetch_sub(1);
            count.reset();
        }
    }
    StreamSlot(const StreamSlot&) = delete;
    StreamSlot& operator=(const StreamSlot&) = delete;
    ~StreamSlot() {
        if (count) {
            count->fetch_sub(1);
        }
    }
    [[nodiscard]] bool held() const { return count != nullptr; }
};

}  // namespace podclass::api
