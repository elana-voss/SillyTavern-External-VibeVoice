// test_voices.cpp - voice names, the voice folder under each model, uploads.
#include <doctest/doctest.h>

#include <filesystem>

#include "fake_engine.hpp"
#include "voices.hpp"

using namespace stvv;
using stvv::test::FakeEngine;
using stvv::test::TempDir;

TEST_CASE("voice names: ASCII letters, digits, space, - and _ only") {
    CHECK(valid_voice_name("Emma"));
    CHECK(valid_voice_name("My voice_2-b"));
    CHECK_FALSE(valid_voice_name(""));
    CHECK_FALSE(valid_voice_name(" lead"));
    CHECK_FALSE(valid_voice_name("trail "));
    CHECK_FALSE(valid_voice_name("../evil"));
    CHECK_FALSE(valid_voice_name("a/b"));
    CHECK_FALSE(valid_voice_name("a\\b"));
    CHECK_FALSE(valid_voice_name("C:x"));
    CHECK_FALSE(valid_voice_name("x.wav"));
    CHECK_FALSE(valid_voice_name("J\xC3\xBCrgen"));
    CHECK_FALSE(valid_voice_name("con"));
    CHECK_FALSE(valid_voice_name("COM1"));
    CHECK(valid_voice_name("COMET"));
    CHECK(valid_voice_name(std::string(64, 'a')));
    CHECK_FALSE(valid_voice_name(std::string(65, 'a')));
}

TEST_CASE("1.5B voices are the WAVs in voices/, sorted, odd names skipped") {
    TempDir d;
    d.touch("b.wav");
    d.touch("A voice.wav");
    d.touch("notes.txt");
    d.touch("bad.name.wav");
    VoiceStore store(ModelKind::Large15B, d.str());
    const auto v = store.list();
    REQUIRE(v.size() == 2);
    CHECK(v[0].name == "A voice");
    CHECK(v[1].name == "b");
    CHECK(v[1].path == d.str() + "/b.wav");
    CHECK(store.find("b"));
    CHECK_FALSE(store.find("c"));
    CHECK_FALSE(store.find("../b"));
}

TEST_CASE("0.5B voices are the voice-*.gguf files in models/") {
    TempDir d;
    d.touch("voice-en-Emma.gguf");
    d.touch("tokenizer.gguf");
    d.touch("x.wav");
    VoiceStore store(ModelKind::Realtime05B, d.str());
    const auto v = store.list();
    REQUIRE(v.size() == 1);
    CHECK(v[0].name == "en-Emma");
    CHECK(v[0].path == d.str() + "/voice-en-Emma.gguf");
}

TEST_CASE("an upload is saved when it is a WAV of at most 60 s") {
    TempDir    d;
    FakeEngine e;
    VoiceStore store(ModelKind::Large15B, d.str());
    std::string detail;
    CHECK(store.add("New", "RIFF....", e, &detail) == UploadError::Ok);
    CHECK(std::filesystem::is_regular_file(d.path / "New.wav"));
    CHECK_FALSE(std::filesystem::exists(d.path / ".upload.tmp"));
    CHECK(store.add("New", "RIFF....", e, &detail) == UploadError::Exists);
}

TEST_CASE("an upload is refused for each fault, nothing left behind") {
    TempDir    d;
    FakeEngine e;
    std::string detail;
    CHECK(VoiceStore(ModelKind::Realtime05B, d.str()).add("a", "x", e, &detail) ==
          UploadError::NeedsLargeModel);
    VoiceStore store(ModelKind::Large15B, d.str());
    CHECK(store.add("../a", "x", e, &detail) == UploadError::BadName);
    CHECK(store.add("a", "", e, &detail) == UploadError::Empty);
    e.seconds = -1;
    CHECK(store.add("a", "x", e, &detail) == UploadError::NotWav);
    e.seconds = 0;
    CHECK(store.add("a", "x", e, &detail) == UploadError::Empty);
    e.seconds = 60.5;
    CHECK(store.add("a", "x", e, &detail) == UploadError::TooLong);
    CHECK(std::filesystem::is_empty(d.path));
}
