#include "api/router.hpp"

#include <gtest/gtest.h>

using namespace podclass::api;

namespace {
Handler ok_handler() {
    return [](const ApiRequest&) { return json_response(200, {{"ok", true}}); };
}
}  // namespace

TEST(Router, MatchesLiteralAndParameterisedPaths) {
    Router r;
    r.add({Method::Get, "/api/v1/health", ok_handler()});
    r.add({Method::Get, "/api/v1/lessons/{id}/events", ok_handler()});

    EXPECT_EQ(r.find(Method::Get, "/api/v1/health").kind, Lookup::Kind::Found);
    const auto hit = r.find(Method::Get, "/api/v1/lessons/lsn_42/events");
    ASSERT_EQ(hit.kind, Lookup::Kind::Found);
    EXPECT_EQ(hit.params.at("id"), "lsn_42");
}

TEST(Router, UnknownPathIsNotFoundAndNearMissesDoNotMatch) {
    Router r;
    r.add({Method::Get, "/api/v1/lessons/{id}", ok_handler()});
    EXPECT_EQ(r.find(Method::Get, "/nope").kind, Lookup::Kind::NotFound);
    EXPECT_EQ(r.find(Method::Get, "/api/v1/lessons").kind, Lookup::Kind::NotFound);   // missing id
    EXPECT_EQ(r.find(Method::Get, "/api/v1/lessons/").kind, Lookup::Kind::NotFound);  // empty id
    EXPECT_EQ(r.find(Method::Get, "/api/v1/lessons/a/b").kind,
              Lookup::Kind::NotFound);  // extra segment
    EXPECT_EQ(r.find(Method::Get, "/api/v1/lessons/a/").kind,
              Lookup::Kind::NotFound);  // trailing slash
}

TEST(Router, WrongMethodListsTheAllowedOnes) {
    Router r;
    r.add({Method::Get, "/api/v1/lessons/{id}", ok_handler()});
    r.add({Method::Delete, "/api/v1/lessons/{id}", ok_handler()});
    const auto miss = r.find(Method::Post, "/api/v1/lessons/x");
    ASSERT_EQ(miss.kind, Lookup::Kind::MethodNotAllowed);
    ASSERT_EQ(miss.allowed.size(), 2U);
    EXPECT_EQ(miss.allowed[0], Method::Get);
    EXPECT_EQ(miss.allowed[1], Method::Delete);
}
