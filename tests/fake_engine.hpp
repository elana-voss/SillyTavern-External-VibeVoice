// fake_engine.hpp - an Engine without a model for the tests: it fails each
// way the real one can (render error, a file that is not a WAV, an empty or
// too long WAV), as each test sets it, and can hold a render until a test
// lets it go or until the client cancels it; wav() makes a real WAV file; a scratch folder per test.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <random>
#include <string>
#include <thread>

#include "engine.hpp"

namespace stvv::test {

class FakeEngine : public Engine {
public:
    std::string load_error;               // what load() returns
    RenderResult next{true, "RIFFfake", ""};  // what render() returns
    double       seconds = 10.0;          // what wav_seconds() returns
    std::string  last_text, last_voice_path;
    std::function<void()> on_render;      // run inside render() when set
    bool hold_until_cancelled = false;    // render() waits (10 s at most) for cancelled()
    std::atomic<bool> saw_cancelled{false};

    std::string load(ModelKind, const std::string&, const std::string&) override {
        return load_error;
    }
    RenderResult render(const std::string& text, const Voice& voice,
                        const Cancelled& cancelled) override {
        last_text       = text;
        last_voice_path = voice.path;
        if (on_render) on_render();
        if (hold_until_cancelled) {
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            while (std::chrono::steady_clock::now() < end) {
                if (cancelled()) {
                    saw_cancelled = true;
                    return RenderResult{false, "", "cancelled", true};
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        return next;
    }
    double wav_seconds(const std::string&) override { return seconds; }
};

// A RIFF/WAVE file of 8-bit mono PCM at 8 kHz holding that many seconds.
inline std::string wav(double seconds) {
    const auto bytes = static_cast<std::uint32_t>(seconds * 8000);
    auto le32 = [](std::uint32_t v) {
        return std::string{static_cast<char>(v), static_cast<char>(v >> 8),
                           static_cast<char>(v >> 16), static_cast<char>(v >> 24)};
    };
    std::string w = "RIFF" + le32(36 + bytes) + "WAVEfmt " + le32(16);
    w += std::string("\x01\x00\x01\x00", 4);  // PCM, mono
    w += le32(8000) + le32(8000);  // rate, bytes per second
    w += std::string("\x01\x00\x08\x00", 4);  // block align 1, 8 bits
    w += "data" + le32(bytes) + std::string(bytes, '\x80');
    return w;
}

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
