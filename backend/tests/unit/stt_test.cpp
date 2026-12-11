#include <gtest/gtest.h>

#include <cmath>

#include "api/api_gateway.hpp"
#include "api/stt_routes.hpp"
#include "audio/wav_reader.hpp"
#include "audio/wav_writer.hpp"
#include "fakes/fake_stt_engine.hpp"

using namespace podclass;
using nlohmann::json;

namespace {

std::string wav(double seconds, int rate = 16000) {
    audio::AudioClip clip;
    clip.sample_rate = rate;
    for (int i = 0; i < static_cast<int>(seconds * rate); ++i) clip.samples.push_back(0.5F * std::sin(static_cast<float>(i) * 0.05F));
    auto bytes = audio::encode_wav_pcm16(clip).value();
    return std::string(bytes.begin(), bytes.end());
}

void put32(std::string& s, std::size_t at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) s[at + static_cast<std::size_t>(i)] = static_cast<char>((v >> (8 * i)) & 0xFFU);
}

}  // namespace

TEST(WavReader, ReadsWhatTheRecorderSends) {
    auto clip = audio::decode_speech_wav(wav(1.0));
    ASSERT_TRUE(clip) << clip.error().message;
    EXPECT_EQ(clip->sample_rate, 16000);
    EXPECT_EQ(clip->samples.size(), 16000U);
    EXPECT_LE(std::abs(clip->samples[100]), 0.51F);
    EXPECT_NEAR(clip->duration_seconds(), 1.0, 1e-9);
}

TEST(WavReader, RefusesOtherShapesWithAClearMessage) {
    EXPECT_FALSE(audio::decode_speech_wav(wav(1.0, 24000)));  // wrong rate
    EXPECT_FALSE(audio::decode_speech_wav("RIFF....WAVE"));
    EXPECT_FALSE(audio::decode_speech_wav(std::string(100, 'x')));
    EXPECT_FALSE(audio::decode_speech_wav(""));
    EXPECT_FALSE(audio::decode_speech_wav(wav(2.0), 1.0));  // too long for the limit given
    auto stereo = wav(0.5);
    stereo[22] = 2;  // channels
    EXPECT_FALSE(audio::decode_speech_wav(stereo));
    auto float32 = wav(0.5);
    float32[20] = 3;  // IEEE float format code
    EXPECT_FALSE(audio::decode_speech_wav(float32));
}

TEST(WavReader, ADataLengthPastTheEndOfTheFileIsRejectedNotRead) {
    auto w = wav(0.5);
    put32(w, 40, 0x7FFFFFF0U);  // claims a gigabyte of audio
    auto r = audio::decode_speech_wav(w);
    ASSERT_FALSE(r);
    EXPECT_EQ(r.error().code, ErrorCode::InvalidArgument);
    for (std::size_t cut = 0; cut < 60; ++cut) EXPECT_FALSE(audio::decode_speech_wav(wav(0.5).substr(0, cut))) << cut;  // ASan: no over-read
}

TEST(WavReader, SkipsExtraChunksBeforeTheAudio) {
    auto w = wav(0.25);
    const std::string extra = std::string("LIST") + std::string("\x04\0\0\0", 4) + "abcd";
    w.insert(36, extra);  // between "fmt " and "data"
    auto r = audio::decode_speech_wav(w);
    ASSERT_TRUE(r) << r.error().message;
    EXPECT_EQ(r->samples.size(), 4000U);
}

namespace {

struct Rig {
    std::shared_ptr<podclass::testing::FakeSttEngine> engine = std::make_shared<podclass::testing::FakeSttEngine>();
    std::unique_ptr<api::ApiGateway> gateway;
    explicit Rig(bool with_engine = true) {
        api::Router router;
        api::register_stt_routes(router, with_engine ? std::shared_ptr<providers::ISTTEngine>(engine) : nullptr);
        gateway = std::make_unique<api::ApiGateway>(std::move(router), api::GatewayOptions{});
    }
    api::ApiResponse post(std::string body, const std::string& type = "audio/wav", std::map<std::string, std::string> query = {}) {
        api::ApiRequest r;
        r.method = api::Method::Post;
        r.path = "/api/v1/stt";
        r.body = std::move(body);
        r.headers["content-type"] = type;
        r.query = std::move(query);
        r.client_ip = "1.2.3.4";
        r.request_id = "req_t";
        return gateway->handle(std::move(r));
    }
};

}  // namespace

TEST(SttRoutes, ReturnsTheTranscriptAndDuration) {
    Rig rig;
    auto r = rig.post(wav(2.0));
    ASSERT_EQ(r.status, 200) << r.body;
    const auto body = json::parse(r.body);
    EXPECT_EQ(body["text"], "what is ohm's law");
    EXPECT_EQ(body["duration_ms"], 2000);
    EXPECT_EQ(body["engine"], "fake-stt");
    EXPECT_EQ(rig.engine->last.audio.samples.size(), 32000U);
}

TEST(SttRoutes, AnEmptyTranscriptIsASuccessSoTheAppCanSayNothingWasHeard) {
    Rig rig;
    rig.engine->answer = "";
    auto r = rig.post(wav(1.0));
    ASSERT_EQ(r.status, 200);
    EXPECT_EQ(json::parse(r.body)["text"], "");
}

TEST(SttRoutes, LanguageHintsAreCheckedAgainstTheEngine) {
    Rig rig;
    EXPECT_EQ(rig.post(wav(1.0), "audio/wav", {{"language", "en"}}).status, 200);
    EXPECT_EQ(rig.post(wav(1.0), "audio/wav", {{"language", "hi"}}).status, 400);  // English-only fake
    EXPECT_EQ(rig.post(wav(1.0), "audio/wav", {{"language", "fr"}}).status, 400);
    rig.engine->hindi = true;
    EXPECT_EQ(rig.post(wav(1.0), "audio/wav", {{"language", "hi"}}).status, 200);
    EXPECT_EQ(rig.engine->last.language, "hi");
}

TEST(SttRoutes, BadAudioAndWrongTypesAreRefusedBeforeTheEngineSeesThem) {
    Rig rig;
    EXPECT_EQ(rig.post("not audio").status, 400);
    EXPECT_EQ(rig.post(wav(1.0, 44100)).status, 400);
    EXPECT_EQ(rig.post(wav(1.0), "application/json").status, 415);
    EXPECT_EQ(rig.post(wav(61.0)).status, 400);  // over 60 s
    EXPECT_TRUE(rig.engine->last.audio.empty());
    EXPECT_EQ(rig.post(std::string(3U * 1024 * 1024, 'x')).status, 413);
}

TEST(SttRoutes, NoModelIs503AndEngineFailureIs502) {
    Rig none(false);
    EXPECT_EQ(none.post(wav(1.0)).status, 503);
    Rig broken;
    broken.engine->fail = true;
    EXPECT_EQ(broken.post(wav(1.0)).status, 502);
}

TEST(SttRoutes, TheAppCanAskWhetherAMicrophoneIsUseful) {
    auto ask = [](Rig& rig) {
        api::ApiRequest r;
        r.method = api::Method::Get;
        r.path = "/api/v1/stt";
        r.client_ip = "1.2.3.4";
        r.request_id = "req_t";
        return json::parse(rig.gateway->handle(std::move(r)).body);
    };
    Rig english;
    EXPECT_EQ(ask(english), (json{{"available", true}, {"languages", {"en"}}}));
    english.engine->hindi = true;
    EXPECT_EQ(ask(english)["languages"], (json{"en", "hi"}));
    Rig none(false);
    EXPECT_EQ(ask(none), (json{{"available", false}, {"languages", json::array()}}));
}
