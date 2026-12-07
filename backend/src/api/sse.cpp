#include "api/sse.hpp"

namespace podclass::api {

std::string format_sse(const services::LessonEvent& event) {
    std::string out = "id: " + std::to_string(event.id) + "\nevent: ";
    // Event names are ours, but never let a stray newline break the framing.
    for (const char c : event.type) {
        out.push_back(c == '\n' || c == '\r' ? ' ' : c);
    }
    out += '\n';
    std::size_t start = 0;
    while (true) {
        const auto end = event.data.find('\n', start);
        out += "data: " + event.data.substr(start, end == std::string::npos ? end : end - start) +
               '\n';
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    out += '\n';
    return out;
}

}  // namespace podclass::api
