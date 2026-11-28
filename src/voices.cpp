// voices.cpp - the voice folder: name rules, listing, saving an upload.
#include "voices.hpp"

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

bool windows_device_name(const std::string& name) {
    const std::string u = upper(name);
    if (u == "CON" || u == "PRN" || u == "AUX" || u == "NUL") return true;
    return u.size() == 4 && (u.rfind("COM", 0) == 0 || u.rfind("LPT", 0) == 0) &&
           u[3] >= '0' && u[3] <= '9';
}

}  // namespace

bool valid_voice_name(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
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
            if (file.size() <= 4 || file.substr(file.size() - 4) != ".wav") continue;
            name = file.substr(0, file.size() - 4);
        } else {
            const std::string pre = kGgufPrefix;
            if (file.size() <= pre.size() + 5 || file.rfind(pre, 0) != 0 ||
                file.substr(file.size() - 5) != ".gguf")
                continue;
            name = file.substr(pre.size(), file.size() - pre.size() - 5);
        }
        if (valid_voice_name(name)) out.push_back({name, path_of(name)});
    }
    std::sort(out.begin(), out.end(),
              [](const Voice& a, const Voice& b) { return a.name < b.name; });
    return out;
}

std::optional<Voice> VoiceStore::find(const std::string& name) const {
    if (!valid_voice_name(name)) return std::nullopt;
    std::error_code ec;
    const std::string path = path_of(name);
    if (!fs::is_regular_file(path, ec)) return std::nullopt;
    return Voice{name, path};
}

UploadError VoiceStore::add(const std::string& name, const std::string& wav_bytes,
                            Engine& engine, std::string* detail) {
    if (!uploads_allowed()) return UploadError::NeedsLargeModel;
    if (!valid_voice_name(name)) return UploadError::BadName;
    if (wav_bytes.empty()) return UploadError::Empty;

    std::lock_guard<std::mutex> lk(upload_mu_);
    std::error_code ec;
    const std::string target = path_of(name);
    if (fs::exists(target, ec)) return UploadError::Exists;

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
    const double seconds = engine.wav_seconds(staging);
    UploadError result = UploadError::Ok;
    if (seconds < 0) result = UploadError::NotWav;
    else if (seconds == 0) result = UploadError::Empty;
    else if (seconds > kMaxVoiceSeconds) result = UploadError::TooLong;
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
