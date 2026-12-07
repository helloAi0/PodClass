#include "api/audio_routes.hpp"

#include <filesystem>
#include <fstream>

#include "api/http_range.hpp"

namespace podclass::api {
namespace {

constexpr std::uint64_t kMaxServedBytes = 256ULL * 1024 * 1024;  // a safety net, not a feature

ApiResponse audio_error(int status, std::string_view code, std::string_view message,
                        const ApiRequest& request) {
    return error_response(status, code, message, false, request.request_id);
}

}  // namespace

void register_audio_routes(Router& router, std::shared_ptr<storage::AudioStore> store) {
    router.add(Route{
        Method::Get, "/api/v1/audio/{file}", [store](const ApiRequest& request) {
            const std::string& file = request.path_params.at("file");
            constexpr std::string_view extension = ".wav";
            if (file.size() <= extension.size() ||
                file.compare(file.size() - extension.size(), extension.size(), extension) != 0) {
                return audio_error(404, "not_found", "no such audio", request);
            }
            const std::string hash = file.substr(0, file.size() - extension.size());
            auto path = store->path_for(hash, extension);  // validates the 64 hex digits
            if (!path) {
                return audio_error(404, "not_found", "no such audio", request);
            }
            std::error_code ec;
            const std::uint64_t size = std::filesystem::file_size(*path, ec);
            if (ec || size > kMaxServedBytes) {
                return audio_error(404, "not_found", "no such audio", request);
            }

            const std::string etag = "\"" + hash + "\"";
            ApiResponse response;
            response.content_type = "audio/wav";
            response.headers.emplace_back("ETag", etag);
            response.headers.emplace_back("Accept-Ranges", "bytes");
            response.headers.emplace_back("Cache-Control", "public, max-age=31536000, immutable");

            if (request.header("if-none-match") == etag) {
                response.status = 304;
                return response;
            }

            const auto range = parse_range(request.header("range"), size);
            if (range.status == RangeStatus::Unsatisfiable) {
                response.status = 416;
                response.headers.emplace_back("Content-Range", "bytes */" + std::to_string(size));
                return response;
            }
            std::uint64_t first = 0;
            std::uint64_t length = size;
            if (range.status == RangeStatus::Satisfiable) {
                first = range.range.first;
                length = range.range.length();
                response.status = 206;
                response.headers.emplace_back("Content-Range",
                                              "bytes " + std::to_string(range.range.first) + "-" +
                                                  std::to_string(range.range.last) + "/" +
                                                  std::to_string(size));
            }
            std::ifstream in(*path, std::ios::binary);
            if (!in) {
                return audio_error(404, "not_found", "no such audio", request);
            }
            in.seekg(static_cast<std::streamoff>(first));
            response.body.resize(static_cast<std::size_t>(length));
            in.read(response.body.data(), static_cast<std::streamsize>(length));
            if (static_cast<std::uint64_t>(in.gcount()) != length) {
                return error_response(500, "internal", "could not read the audio file", false,
                                      request.request_id);
            }
            return response;
        }});
}

}  // namespace podclass::api
