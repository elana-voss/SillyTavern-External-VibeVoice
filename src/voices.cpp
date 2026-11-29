// voices.cpp - the voice folder: name rules, listing, saving an upload.
#include "voices.hpp"

#include "wav_header.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace stvv {

namespace {

constexpr const char* kGgufPrefix = "voice-";

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// The file name without the ending (".wav", ".gguf") in any case, or "".
std::string strip_ending(const std::string& file, const std::string& ending) {
    if (file.size() <= ending.size()) return "";
    if (upper(file.substr(file.size() - ending.size())) != upper(ending)) return "";
    return file.substr(0, file.size() - ending.size());
}

bool windows_device_name(const std::string& name) {
    const std::string u = upper(name);
    if (u == "CON" || u == "PRN" || u == "AUX" || u == "NUL") return true;
    return u.size() == 4 && (u.rfind("COM", 0) == 0 || u.rfind("LPT", 0) == 0) &&
           u[3] >= '0' && u[3] <= '9';
}

// A voice's length in seconds (negative: not a WAV) as an upload's verdict.
UploadError length_error(double seconds) {
    if (seconds < 0) return UploadError::NotWav;
    if (seconds == 0) return UploadError::Empty;
    if (seconds > kMaxVoiceSeconds) return UploadError::TooLong;
    return UploadError::Ok;
}

}  // namespace

bool valid_voice_name(const std::string& name) {
    if (name.empty() || name.size() > kMaxNameChars) return false;
    if (name.front() == ' ' || name.back() == ' ') return false;
    for (const char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_';
        if (!ok) return false;
    }
    return !windows_device_name(name);
}

VoiceStore::VoiceStore(ModelKind kind, std::string dir) : kind_(kind), dir_(std::move(dir)) {}

std::string VoiceStore::path_of(const std::string& name) const {
    const std::string file = uploads_allowed() ? name + ".wav" : kGgufPrefix + name + ".gguf";
    return (fs::path(dir_) / file).generic_string();
}

std::vector<Voice> VoiceStore::list() const {
    std::vector<Voice> out;
    std::error_code ec;
    for (fs::directory_iterator it(dir_, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        // A name with characters outside ASCII cannot be converted; skip it.
        std::string file;
        try {
            file = it->path().filename().string();
        } catch (const std::exception&) {
            continue;
        }
        std::string name;
        if (uploads_allowed()) {
            name = strip_ending(file, ".wav");
        } else {
            const std::string pre = kGgufPrefix;
            name = strip_ending(file, ".gguf");
            if (name.rfind(pre, 0) != 0) continue;
            name.erase(0, pre.size());
        }
        // The file's own path: its ending may be in capitals (Emma.WAV).
        if (valid_voice_name(name)) out.push_back({name, it->path().generic_string()});
    }
    std::sort(out.begin(), out.end(),
              [](const Voice& a, const Voice& b) { return a.name < b.name; });
    return out;
}

std::optional<Voice> VoiceStore::find(const std::string& name) const {
    if (!valid_voice_name(name)) return std::nullopt;
    for (const Voice& v : list())
        if (v.name == name) return v;
    return std::nullopt;
}

UploadError VoiceStore::add(const std::string& name, const std::string& wav_bytes,
                            Engine& engine, std::string* detail) {
    if (!uploads_allowed()) return UploadError::NeedsLargeModel;
    if (!valid_voice_name(name)) return UploadError::BadName;
    if (wav_bytes.empty()) return UploadError::Empty;
    // The header first: a decoder sizes its buffers by the header's claim.
    const UploadError claimed = length_error(wav_header_seconds(wav_bytes));
    if (claimed != UploadError::Ok) return claimed;

    std::lock_guard<std::mutex> lk(upload_mu_);
    std::error_code ec;
    const std::string target = path_of(name);
    if (find(name) || fs::exists(target, ec)) return UploadError::Exists;
    fs::create_directories(dir_, ec);  // a missing folder; a failure shows at the write

    const std::string staging = (fs::path(dir_) / ".upload.tmp").generic_string();
    {
        std::ofstream out(staging, std::ios::binary | std::ios::trunc);
        out.write(wav_bytes.data(), static_cast<std::streamsize>(wav_bytes.size()));
        if (!out) {
            *detail = "cannot write " + staging;
            fs::remove(staging, ec);  // best effort; the next upload truncates it
            return UploadError::Io;
        }
    }
    const UploadError result = length_error(engine.wav_seconds(staging));
    if (result != UploadError::Ok) {
        fs::remove(staging, ec);  // best effort; the next upload truncates it
        return result;
    }
    fs::rename(staging, target, ec);
    if (ec) {
        *detail = "cannot save " + target + ": " + ec.message();
        fs::remove(staging, ec);  // best effort; the next upload truncates it
        return UploadError::Io;
    }
    return UploadError::Ok;
}

}  // namespace stvv
