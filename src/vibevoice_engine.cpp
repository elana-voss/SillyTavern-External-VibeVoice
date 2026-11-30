// vibevoice_engine.cpp - the Engine on vibevoice.cpp's C API: vv_capi_load
// once, vv_capi_tts_wav_buffer per render, its WAV handed back in memory
// (cancelled() is asked about once per speech window or step; a cancelled
// render hands back nothing), vv_load_wav to measure an uploaded WAV.
// vibevoice.cpp's error log lines are printed to the console and the first
// error line of a call becomes the error text.
#include "vibevoice_engine.hpp"

#include <cstdio>

#include "vibevoice.h"
#include "vibevoice_capi.h"

namespace stvv {

namespace {

thread_local std::string t_last_error;

int ask_cancelled(void* user) {
    const auto* cancelled = static_cast<const Cancelled*>(user);
    return (*cancelled && (*cancelled)()) ? 1 : 0;
}

void keep_wav(const unsigned char* bytes, size_t n_bytes, void* user) {
    static_cast<std::string*>(user)->assign(reinterpret_cast<const char*>(bytes), n_bytes);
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

VibeVoiceEngine::VibeVoiceEngine() {
    vv_set_log_callback(on_log, nullptr);
}

std::string VibeVoiceEngine::load(ModelKind kind, const std::string& model_path,
                                  const std::string& tokenizer_path) {
    std::lock_guard<std::mutex> lk(mu_);
    t_last_error.clear();
    kind_ = kind;
    const int rc = vv_capi_load(model_path.c_str(), tokenizer_path.c_str(), nullptr, 0);
    return rc == 0 ? std::string() : failure("loading the model", rc);
}

RenderResult VibeVoiceEngine::render(const std::string& text, const Voice& voice,
                                     const Cancelled& cancelled) {
    std::lock_guard<std::mutex> lk(mu_);
    t_last_error.clear();
    const char* ref = voice.path.c_str();
    const bool  large = kind_ == ModelKind::Large15B;
    RenderResult r;
    const int rc = vv_capi_tts_wav_buffer(
        text.c_str(), large ? nullptr : ref, large ? &ref : nullptr, large ? 1 : 0, 0, 0.0f, 0, 0,
        ask_cancelled, const_cast<Cancelled*>(&cancelled), keep_wav, &r.wav);
    if (rc == VV_ERR_CANCELLED) {
        r.cancelled = true;
        r.error     = "the render was cancelled: the client closed the connection";
        return r;
    }
    if (rc != 0) {
        r.error = failure("rendering", rc);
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
