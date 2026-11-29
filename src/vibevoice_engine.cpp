// vibevoice_engine.cpp - the Engine on vibevoice.cpp's C API: vv_capi_load
// once, vv_capi_tts_cancellable per render (cancelled() is asked about once
// per speech window or step; a cancelled render writes nothing) into a temp WAV that is read back and
// removed, vv_load_wav to measure an uploaded WAV. vibevoice.cpp's error log
// lines are printed to the console and the first error line of a call
// becomes the error text.
#include "vibevoice_engine.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "vibevoice.h"
#include "vibevoice_capi.h"

namespace stvv {

namespace {

thread_local std::string t_last_error;

int ask_cancelled(void* user) {
    const auto* cancelled = static_cast<const Cancelled*>(user);
    return (*cancelled && (*cancelled)()) ? 1 : 0;
}

void on_log(vv_log_level level, const char* msg, void* /*user*/) {
    if (level > VV_LOG_WARN || !msg) return;
    std::fprintf(stderr, "vibevoice: %s\n", msg);
    // The first error of a call is the cause; the C API logs a generic
    // "generate rc=..." line after it.
    if (level == VV_LOG_ERROR && t_last_error.empty()) t_last_error = msg;
}

std::string failure(const char* what, int rc) {
    std::string s = std::string(what) + " failed (code " + std::to_string(rc) + ")";
    if (!t_last_error.empty()) s += ": " + t_last_error;
    return s;
}

}  // namespace

VibeVoiceEngine::VibeVoiceEngine(std::string tmp_dir) : tmp_dir_(std::move(tmp_dir)) {
    vv_set_log_callback(on_log, nullptr);
}

std::string VibeVoiceEngine::load(ModelKind kind, const std::string& model_path,
                                  const std::string& tokenizer_path) {
    std::lock_guard<std::mutex> lk(mu_);
    t_last_error.clear();
    kind_ = kind;
    const int rc = vv_capi_load(model_path.c_str(), nullptr, tokenizer_path.c_str(),
                                nullptr, 0);
    return rc == 0 ? std::string() : failure("loading the model", rc);
}

RenderResult VibeVoiceEngine::render(const std::string& text, const Voice& voice,
                                     const Cancelled& cancelled) {
    std::lock_guard<std::mutex> lk(mu_);
    t_last_error.clear();
    const std::string wav_path = (std::filesystem::path(tmp_dir_) / "render.wav").string();
    std::error_code ec;
    std::filesystem::remove(wav_path, ec);  // a leftover from a crashed run; absent is fine

    const char* ref = voice.path.c_str();
    const bool  large = kind_ == ModelKind::Large15B;
    const int rc = vv_capi_tts_cancellable(
        text.c_str(), large ? nullptr : ref, large ? &ref : nullptr, large ? 1 : 0,
        wav_path.c_str(), 0, 0.0f, 0, 0, ask_cancelled, const_cast<Cancelled*>(&cancelled));
    RenderResult r;
    if (rc == VV_ERR_CANCELLED) {
        r.cancelled = true;
        r.error     = "the render was cancelled: the client closed the connection";
        return r;
    }
    if (rc != 0) {
        r.error = failure("rendering", rc);
        return r;
    }
    {
        std::ifstream in(wav_path, std::ios::binary);
        r.wav.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    std::filesystem::remove(wav_path, ec);  // a file left behind is overwritten next time
    if (r.wav.empty()) {
        r.error = "rendering wrote no audio";
        return r;
    }
    r.ok = true;
    return r;
}

double VibeVoiceEngine::wav_seconds(const std::string& path) {
    vv_audio a{};
    if (vv_load_wav(path.c_str(), &a) != 0 || a.sample_rate <= 0) {
        vv_audio_free(&a);
        return -1.0;
    }
    const double seconds = static_cast<double>(a.n_samples) / a.sample_rate;
    vv_audio_free(&a);
    return seconds;
}

}  // namespace stvv
