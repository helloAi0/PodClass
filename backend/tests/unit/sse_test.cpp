#include "api/sse.hpp"

#include <gtest/gtest.h>

using namespace podclass;

TEST(Sse, FormatsIdEventAndData) {
    services::LessonEvent e;
    e.id = 3;
    e.type = "segment.ready";
    e.data = R"({"a":1})";
    EXPECT_EQ(api::format_sse(e), "id: 3\nevent: segment.ready\ndata: {\"a\":1}\n\n");
}

TEST(Sse, MultiLineDataBecomesSeveralDataLines) {
    services::LessonEvent e;
    e.id = 1;
    e.type = "t";
    e.data = "one\ntwo";
    EXPECT_EQ(api::format_sse(e), "id: 1\nevent: t\ndata: one\ndata: two\n\n");
}

TEST(Sse, ANewlineInTheEventNameCannotBreakFraming) {
    services::LessonEvent e;
    e.id = 1;
    e.type = "a\nb";
    e.data = "x";
    EXPECT_EQ(api::format_sse(e), "id: 1\nevent: a b\ndata: x\n\n");
}

TEST(Sse, KeepaliveIsAComment) {
    EXPECT_EQ(api::sse_keepalive().substr(0, 1), ":");
    EXPECT_EQ(api::sse_retry(3000), "retry: 3000\n\n");
}
