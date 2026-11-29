// vibevoice_engine.hpp - the Engine on vibevoice.cpp's C API (the only file
// pair that names it). Each render goes through a temp WAV in tmp_dir.
#pragma once

#include <mutex>
#include <string>

#include "engine.hpp"

namespace stvv {

class VibeVoiceEngine : public Engine {
public:
    // tmp_dir: a folder for the render's temp WAV; paths reach vibevoice.cpp's
    // ANSI fopen, so the caller passes relative ASCII paths.
    explicit VibeVoiceEngine(std::string tmp_dir);

    std::string  load(ModelKind kind, const std::string& model_path,
                      const std::string& tokenizer_path) override;
    RenderResult render(const std::string& text, const Voice& voice,
                        const Cancelled& cancelled) override;
    double       wav_seconds(const std::string& path) override;

private:
    std::string tmp_dir_;
    ModelKind   kind_ = ModelKind::Large15B;
    std::mutex  mu_;  // one render at a time; the temp WAV has one name
};

}  // namespace stvv
