// test_voices.cpp - voice names, the voice folder under each model, uploads.
#include <doctest/doctest.h>

#include <filesystem>

#include "fake_engine.hpp"
#include "voices.hpp"

using namespace stvv;
using stvv::test::FakeEngine;
using stvv::test::TempDir;
using stvv::test::wav;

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
    CHECK(store.add("New", wav(1), e, &detail) == UploadError::Ok);
    CHECK(std::filesystem::is_regular_file(d.path / "New.wav"));
    CHECK_FALSE(std::filesystem::exists(d.path / ".upload.tmp"));
    CHECK(store.add("New", wav(1), e, &detail) == UploadError::Exists);
}

TEST_CASE("a voice file ending in capitals is listed and found by its own path") {
    TempDir d;
    d.touch("Emma.WAV");
    d.touch("voice-en-Carter_man.GGUF");
    VoiceStore large(ModelKind::Large15B, d.str());
    REQUIRE(large.list().size() == 1);
    REQUIRE(large.find("Emma"));
    CHECK(large.find("Emma")->path == d.str() + "/Emma.WAV");
    VoiceStore small(ModelKind::Realtime05B, d.str());
    REQUIRE(small.find("en-Carter_man"));
    CHECK(small.find("en-Carter_man")->path == d.str() + "/voice-en-Carter_man.GGUF");
}

TEST_CASE("an upload under a name whose file ends in capitals is refused as existing") {
    TempDir d;
    d.touch("Emma.WAV");
    FakeEngine  e;
    std::string detail;
    CHECK(VoiceStore(ModelKind::Large15B, d.str()).add("Emma", wav(1), e, &detail) ==
          UploadError::Exists);
}

TEST_CASE("an upload makes a missing voice folder") {
    TempDir     d;
    FakeEngine  e;
    std::string detail;
    VoiceStore  store(ModelKind::Large15B, (d.path / "voices").generic_string());
    CHECK(store.add("New", wav(1), e, &detail) == UploadError::Ok);
    CHECK(std::filesystem::is_regular_file(d.path / "voices" / "New.wav"));
}

TEST_CASE("an upload is refused by its header before the engine reads it") {
    TempDir     d;
    FakeEngine  e;  // would call anything a 10 s WAV
    std::string detail;
    VoiceStore  store(ModelKind::Large15B, d.str());
    CHECK(store.add("a", "garbage", e, &detail) == UploadError::NotWav);
    CHECK(store.add("a", wav(0), e, &detail) == UploadError::Empty);
    CHECK(store.add("a", wav(61), e, &detail) == UploadError::TooLong);
    CHECK(std::filesystem::is_empty(d.path));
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
    CHECK(store.add("a", wav(1), e, &detail) == UploadError::NotWav);
    e.seconds = 0;
    CHECK(store.add("a", wav(1), e, &detail) == UploadError::Empty);
    e.seconds = 60.5;
    CHECK(store.add("a", wav(1), e, &detail) == UploadError::TooLong);
    CHECK(std::filesystem::is_empty(d.path));
}
