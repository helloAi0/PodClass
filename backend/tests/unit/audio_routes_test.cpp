#include "api/audio_routes.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>

#include "api/api_gateway.hpp"

using namespace podclass;
using namespace podclass::api;

namespace {

struct Rig {
    std::filesystem::path dir;
    std::shared_ptr<storage::AudioStore> store;
    std::unique_ptr<ApiGateway> gateway;
    std::string hash;
    std::vector<std::uint8_t> bytes;

    Rig() {
        static std::atomic<int> n{0};
        dir = std::filesystem::temp_directory_path() /
              ("podclass_audio_routes_" + std::to_string(n++) + "_" +
               std::to_string(
                   std::filesystem::file_time_type::clock::now().time_since_epoch().count()));
        std::filesystem::remove_all(dir);
        store = std::make_shared<storage::AudioStore>(dir);
        for (int i = 0; i < 1000; ++i) {
            bytes.push_back(static_cast<std::uint8_t>(i % 251));
        }
        hash = store->put(bytes, ".wav").value().hash;
        Router router;
        register_audio_routes(router, store);
        gateway = std::make_unique<ApiGateway>(std::move(router), GatewayOptions{});
    }
    ~Rig() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    ApiResponse get(const std::string& file, std::map<std::string, std::string> headers = {}) {
        ApiRequest request;
        request.method = Method::Get;
        request.path = "/api/v1/audio/" + file;
        request.headers = std::move(headers);
        request.client_ip = "1.2.3.4";
        request.request_id = "req_t";
        return gateway->handle(std::move(request));
    }
};

std::string header(const ApiResponse& r, const std::string& name) {
    for (const auto& [k, v] : r.headers) {
        if (k == name) {
            return v;
        }
    }
    return {};
}

}  // namespace

TEST(AudioRoutes, ServesTheWholeFileWithCachingHeaders) {
    Rig rig;
    const auto res = rig.get(rig.hash + ".wav");
    ASSERT_EQ(res.status, 200);
    EXPECT_EQ(res.content_type, "audio/wav");
    ASSERT_EQ(res.body.size(), 1000U);
    EXPECT_EQ(static_cast<std::uint8_t>(res.body[300]), rig.bytes[300]);
    EXPECT_EQ(header(res, "Accept-Ranges"), "bytes");
    EXPECT_EQ(header(res, "ETag"), "\"" + rig.hash + "\"");
    EXPECT_NE(header(res, "Cache-Control").find("immutable"), std::string::npos);
}

TEST(AudioRoutes, RangeGives206WithExactlyThoseBytes) {
    Rig rig;
    const auto res = rig.get(rig.hash + ".wav", {{"range", "bytes=10-19"}});
    ASSERT_EQ(res.status, 206);
    EXPECT_EQ(header(res, "Content-Range"), "bytes 10-19/1000");
    ASSERT_EQ(res.body.size(), 10U);
    for (std::size_t i = 0; i < 10; ++i) {
        EXPECT_EQ(static_cast<std::uint8_t>(res.body[i]), rig.bytes[10 + i]);
    }
}

TEST(AudioRoutes, SuffixAndOpenEndedRanges) {
    Rig rig;
    const auto tail = rig.get(rig.hash + ".wav", {{"range", "bytes=-4"}});
    ASSERT_EQ(tail.status, 206);
    EXPECT_EQ(header(tail, "Content-Range"), "bytes 996-999/1000");
    const auto rest = rig.get(rig.hash + ".wav", {{"range", "bytes=990-"}});
    EXPECT_EQ(rest.body.size(), 10U);
}

TEST(AudioRoutes, UnsatisfiableRangeIs416WithTheSize) {
    Rig rig;
    const auto res = rig.get(rig.hash + ".wav", {{"range", "bytes=2000-"}});
    EXPECT_EQ(res.status, 416);
    EXPECT_EQ(header(res, "Content-Range"), "bytes */1000");
}

TEST(AudioRoutes, MalformedRangeIsIgnoredAndTheWholeFileIsSent) {
    Rig rig;
    EXPECT_EQ(rig.get(rig.hash + ".wav", {{"range", "bytes=oops"}}).body.size(), 1000U);
}

TEST(AudioRoutes, MatchingETagGives304WithoutABody) {
    Rig rig;
    const auto res = rig.get(rig.hash + ".wav", {{"if-none-match", "\"" + rig.hash + "\""}});
    EXPECT_EQ(res.status, 304);
    EXPECT_TRUE(res.body.empty());
}

TEST(AudioRoutes, UnknownOrHostileNamesAreNotFound) {
    Rig rig;
    EXPECT_EQ(rig.get(std::string(64, 'a') + ".wav").status, 404);  // well formed, not stored
    EXPECT_EQ(rig.get("short.wav").status, 404);
    EXPECT_EQ(rig.get(rig.hash).status, 404);  // no extension
    EXPECT_EQ(rig.get(rig.hash + ".mp3").status, 404);
    EXPECT_EQ(rig.get("..%2F..%2Fetc%2Fpasswd.wav").status, 404);
    EXPECT_EQ(rig.get(".wav").status, 404);
}
