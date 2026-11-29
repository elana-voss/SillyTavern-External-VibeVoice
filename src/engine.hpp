// engine.hpp - what the server needs from a speech engine: load a model,
// render text with a voice into WAV bytes (stopped when the caller's
// cancelled() turns true), and measure a WAV file.
// vibevoice_engine.cpp implements it on vibevoice.cpp; the tests use a fake.
#pragma once

#include <functional>
#include <string>

namespace stvv {

// The two VibeVoice models the server runs, one at a time.
enum class ModelKind { Large15B, Realtime05B };

// "1.5B" or "0.5B": the label the status route and the console show.
inline const char* model_label(ModelKind kind) {
    return kind == ModelKind::Large15B ? "1.5B" : "0.5B";
}

// A voice: its name (also its id) and the file the engine reads:
// a WAV for the 1.5B, a voice gguf for the 0.5B.
struct Voice {
    std::string name;
    std::string path;
};

// Asked during a render; true stops it (the client closed the connection).
using Cancelled = std::function<bool()>;

struct RenderResult {
    bool        ok = false;
    std::string wav;    // a complete WAV file when ok
    std::string error;  // what went wrong when not ok
    bool        cancelled = false;  // stopped by cancelled(); no audio
};

class Engine {
public:
    virtual ~Engine() = default;
    // Loads the model once; returns "" on success, else the reason.
    virtual std::string load(ModelKind kind, const std::string& model_path,
                             const std::string& tokenizer_path) = 0;
    // Renders text with the voice. Calls are serialized: one render at a time.
    // A render that waited for its turn asks cancelled() before it starts.
    virtual RenderResult render(const std::string& text, const Voice& voice,
                                const Cancelled& cancelled) = 0;
    // Length of a WAV file in seconds; negative when it cannot be read as a WAV.
    virtual double wav_seconds(const std::string& path) = 0;
};

}  // namespace stvv
