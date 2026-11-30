// vibevoice_engine.hpp - the Engine on vibevoice.cpp's C API (the only file
// pair that names it). Each render's WAV is handed back in memory.
#pragma once

#include <mutex>
#include <string>

#include "engine.hpp"

namespace stvv {

class VibeVoiceEngine : public Engine {
public:
    VibeVoiceEngine();

    std::string  load(ModelKind kind, const std::string& model_path,
                      const std::string& tokenizer_path) override;
    RenderResult render(const std::string& text, const Voice& voice,
                        const Cancelled& cancelled) override;
    double       wav_seconds(const std::string& path) override;

private:
    ModelKind   kind_ = ModelKind::Large15B;
    std::mutex  mu_;  // one render at a time
};

}  // namespace stvv
