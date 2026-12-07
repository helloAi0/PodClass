// sse.hpp - Server-Sent Events wire format (text/event-stream).
#pragma once

#include <string>

#include "services/event_hub.hpp"

namespace podclass::api {

// "id: 3\nevent: segment.ready\ndata: {...}\n\n". Newlines inside data become
// several "data:" lines, as the specification requires.
[[nodiscard]] std::string format_sse(const services::LessonEvent& event);

[[nodiscard]] inline std::string sse_keepalive() {
    return ": keepalive\n\n";
}
// Tells the browser how long to wait before it reconnects.
[[nodiscard]] inline std::string sse_retry(int milliseconds) {
    return "retry: " + std::to_string(milliseconds) + "\n\n";
}

}  // namespace podclass::api
