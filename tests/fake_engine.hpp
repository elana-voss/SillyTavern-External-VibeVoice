// fake_engine.hpp - an Engine without a model for the tests: it fails each
// way the real one can (render error, a file that is not a WAV, an empty or
// too long WAV), as each test sets it, and a scratch folder per test.
#pragma once

#include <cstdio>
#include <filesystem>
#include <random>
#include <string>

#include "engine.hpp"

namespace stvv::test {

class FakeEngine : public Engine {
public:
    std::string load_error;               // what load() returns
    RenderResult next{true, "RIFFfake", ""};  // what render() returns
    double       seconds = 10.0;          // what wav_seconds() returns
    std::string  last_text, last_voice_path;

    std::string load(ModelKind, const std::string&, const std::string&) override {
        return load_error;
    }
    RenderResult render(const std::string& text, const Voice& voice) override {
        last_text       = text;
        last_voice_path = voice.path;
        return next;
    }
    double wav_seconds(const std::string&) override { return seconds; }
};

// A fresh empty folder under the system temp folder, removed at the end.
struct TempDir {
    std::filesystem::path path;
    TempDir() {
        std::random_device rd;
        path = std::filesystem::temp_directory_path() /
               ("stvv-test-" + std::to_string(rd()) + std::to_string(rd()));
        std::filesystem::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);  // best effort; temp is cleaned anyway
    }
    std::string str() const { return path.generic_string(); }
    void touch(const std::string& name) const {
        std::FILE* f = std::fopen((path / name).string().c_str(), "wb");
        if (f) std::fclose(f);
    }
};

}  // namespace stvv::test
