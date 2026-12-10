#include "api/image_routes.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>

#include "api/api_gateway.hpp"
#include "fakes/sample_image.hpp"
#include "util/ids.hpp"

using namespace podclass;
using namespace podclass::api;
using namespace podclass::testing;

namespace {

struct Rig {
    std::filesystem::path dir;
    std::shared_ptr<storage::ImageStore> store;
    std::unique_ptr<ApiGateway> gateway;

    explicit Rig(storage::ImageStoreLimits limits = {}) {
        static std::atomic<int> n{0};
        dir = std::filesystem::temp_directory_path() /
              ("podclass_image_routes_" + std::to_string(n++) + "_" +
               std::to_string(std::filesystem::file_time_type::clock::now().time_since_epoch().count()));
        std::filesystem::remove_all(dir);
        store = std::make_shared<storage::ImageStore>(dir, limits);
        Router router;
        register_image_routes(router, store);
        gateway = std::make_unique<ApiGateway>(std::move(router), GatewayOptions{});
    }
    ~Rig() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    ApiResponse call(Method m, const std::string& path, std::string body = "", const std::string& type = "") {
        ApiRequest r;
        r.method = m;
        r.path = path;
        r.body = std::move(body);
        if (!type.empty()) r.headers["content-type"] = type;
        r.client_ip = "1.2.3.4";
        r.request_id = "req_t";
        return gateway->handle(std::move(r));
    }
    ApiResponse upload(std::string body, const std::string& type) { return call(Method::Post, "/api/v1/images", std::move(body), type); }
    std::size_t files_on_disk() const {
        std::size_t n = 0;
        std::error_code ec;
        if (!std::filesystem::exists(dir)) return 0;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) n += e.is_regular_file() ? 1U : 0U;
        return n;
    }
};

}  // namespace

TEST(ImageRoutes, UploadStoresOnlyTheCleanedPhotoUnderARandomName) {
    Rig rig;
    const auto original = jpeg(640, 480, true);
    auto r = rig.upload(original, "image/jpeg");
    ASSERT_EQ(r.status, 201) << r.body;
    const auto body = nlohmann::json::parse(r.body);
    const std::string id = body["id"];
    EXPECT_TRUE(util::is_image_id(id));
    EXPECT_EQ(body["format"], "jpeg");
    EXPECT_EQ(body["width"], 640);
    EXPECT_EQ(body["height"], 480);
    EXPECT_EQ(body["exif_orientation"], 6);
    EXPECT_GT(body["removed_bytes"].get<int>(), 0);

    const auto got = rig.call(Method::Get, "/api/v1/images/" + id);
    ASSERT_EQ(got.status, 200);
    EXPECT_EQ(got.content_type, "image/jpeg");
    EXPECT_EQ(got.body.find("GPS"), std::string::npos);  // no location data is kept
    EXPECT_EQ(got.body.find("Exif"), std::string::npos);
    EXPECT_LT(got.body.size(), original.size());
    // The stored file name is the server's, never the client's.
    ASSERT_EQ(rig.files_on_disk(), 1U);
    for (const auto& e : std::filesystem::directory_iterator(rig.dir)) EXPECT_EQ(e.path().stem().string(), id);
}

TEST(ImageRoutes, StoredPngHasNoMetadataEither) {
    Rig rig;
    auto r = rig.upload(png(320, 200, true, "TRAILING"), "image/png");
    ASSERT_EQ(r.status, 201) << r.body;
    const auto got = rig.call(Method::Get, "/api/v1/images/" + nlohmann::json::parse(r.body)["id"].get<std::string>());
    EXPECT_EQ(got.content_type, "image/png");
    EXPECT_EQ(got.body, png(320, 200, false));
}

TEST(ImageRoutes, ARenamedProgramIsRejectedWhateverItIsCalled) {
    Rig rig;
    const std::string exe("MZ\x90\0\x03\0\0\0 This program cannot be run in DOS mode", 45);
    for (const char* type : {"image/jpeg", "image/png"}) {
        auto r = rig.upload(exe, type);
        EXPECT_EQ(r.status, 400) << type;
    }
    EXPECT_EQ(rig.files_on_disk(), 0U);
}

TEST(ImageRoutes, TheDeclaredTypeMustAgreeWithTheBytes) {
    Rig rig;
    EXPECT_EQ(rig.upload(png(100, 100, false), "image/jpeg").status, 400);
    EXPECT_EQ(rig.files_on_disk(), 0U);
}

TEST(ImageRoutes, OtherMediaTypesAndEmptyBodiesAreRefused) {
    Rig rig;
    EXPECT_EQ(rig.upload(jpeg(100, 100, false), "application/json").status, 415);
    EXPECT_EQ(rig.upload(jpeg(100, 100, false), "text/html").status, 415);
    EXPECT_EQ(rig.upload("", "image/jpeg").status, 400);
}

TEST(ImageRoutes, TheBodyLimitIsHigherHereThanElsewhereButNotUnlimited) {
    Rig rig;
    EXPECT_EQ(rig.upload(std::string(9U * 1024 * 1024, 'x'), "image/jpeg").status, 413);
    // 2 MiB is over the ordinary 1 MiB API limit but fine for a photo: it reaches the image checks (400, not 413).
    EXPECT_EQ(rig.upload(std::string(2U * 1024 * 1024, 'x'), "image/jpeg").status, 400);
}

TEST(ImageRoutes, DeleteRemovesThePhotoAndIsRepeatable) {
    Rig rig;
    auto r = rig.upload(jpeg(100, 100, false), "image/jpeg");
    const std::string id = nlohmann::json::parse(r.body)["id"];
    EXPECT_EQ(rig.call(Method::Delete, "/api/v1/images/" + id).status, 204);
    EXPECT_EQ(rig.call(Method::Get, "/api/v1/images/" + id).status, 404);
    EXPECT_EQ(rig.call(Method::Delete, "/api/v1/images/" + id).status, 204);
    EXPECT_EQ(rig.files_on_disk(), 0U);
}

TEST(ImageRoutes, MalformedAndTraversalIdsNeverTouchTheDisk) {
    Rig rig;
    for (const char* id : {"..", "img_../../etc/passwd", "img_0123456789abcdeg", "lsn_0123456789abcdef", "x"}) {
        EXPECT_EQ(rig.call(Method::Get, std::string("/api/v1/images/") + id).status, 404) << id;
        EXPECT_EQ(rig.call(Method::Delete, std::string("/api/v1/images/") + id).status, 404) << id;
    }
    EXPECT_EQ(rig.call(Method::Get, "/api/v1/images/img_0123456789abcdef").status, 404);
}

TEST(ImageRoutes, AFullStoreAnswers429) {
    storage::ImageStoreLimits limits;
    limits.max_files = 2;
    Rig rig(limits);
    EXPECT_EQ(rig.upload(jpeg(100, 100, false), "image/jpeg").status, 201);
    EXPECT_EQ(rig.upload(jpeg(101, 100, false), "image/jpeg").status, 201);
    auto r = rig.upload(jpeg(102, 100, false), "image/jpeg");
    EXPECT_EQ(r.status, 429);
    EXPECT_EQ(rig.files_on_disk(), 2U);
}

TEST(ImageRoutes, TwoUploadsOfTheSamePhotoGetDifferentIds) {
    Rig rig;
    auto a = nlohmann::json::parse(rig.upload(jpeg(100, 100, false), "image/jpeg").body)["id"];
    auto b = nlohmann::json::parse(rig.upload(jpeg(100, 100, false), "image/jpeg").body)["id"];
    EXPECT_NE(a, b);
}
