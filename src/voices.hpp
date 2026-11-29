// voices.hpp - the voices the server offers, read from a folder on each call.
// Under the 1.5B a voice is a WAV in voices/ (name = file name without .wav),
// and uploads add one; under the 0.5B a voice is a voice-*.gguf in models/
// (name = file name without "voice-" and ".gguf"), and uploads are refused.
#pragma once

#include <cstddef>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "engine.hpp"

namespace stvv {

// The longest voice an upload may carry, in seconds.
constexpr int kMaxVoiceSeconds = 60;

// The longest voice name, in characters.
constexpr size_t kMaxNameChars = 64;

// A voice name: 1-kMaxNameChars ASCII letters, digits, spaces, '-' and '_', no space at
// either end, not a Windows device name (CON, NUL, COM1, ...). Such a name is
// also a safe file name: no path separator, no "..", no drive.
bool valid_voice_name(const std::string& name);

// Why an upload was refused, or Ok.
enum class UploadError { Ok, NeedsLargeModel, BadName, Exists, NotWav, Empty, TooLong, Io };

class VoiceStore {
public:
    VoiceStore(ModelKind kind, std::string dir);

    // Every voice in the folder, sorted by name, the ending in any case;
    // files whose name is not a valid voice name are skipped. find() looks
    // the name up in that list.
    std::vector<Voice> list() const;
    std::optional<Voice> find(const std::string& name) const;
    ModelKind kind() const { return kind_; }
    bool uploads_allowed() const { return kind_ == ModelKind::Large15B; }

    // Saves an uploaded WAV under the name: its header checked (a PCM or
    // float WAV, wav_header.hpp), written to a staging file (the folder made
    // when missing), measured by the engine, renamed to <name>.wav when it is a WAV of at
    // most kMaxVoiceSeconds. *detail gets a message for Io.
    UploadError add(const std::string& name, const std::string& wav_bytes, Engine& engine,
                    std::string* detail);

private:
    std::string path_of(const std::string& name) const;

    ModelKind   kind_;
    std::string dir_;
    std::mutex  upload_mu_;  // one upload at a time: one staging file, no name race
};

}  // namespace stvv
