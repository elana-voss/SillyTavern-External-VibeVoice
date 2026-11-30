// settings.cpp - see settings.hpp.
#include "settings.hpp"

#include <cctype>

namespace stvv {

namespace {

const std::string kBom = "\xEF\xBB\xBF";

bool space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

std::string trimmed(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && space(s[b])) ++b;
    while (e > b && space(s[e - 1])) --e;
    return s.substr(b, e - b);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The text without its BOM: UTF-8 kept, UTF-16 (BOM FF FE or FE FF, as
// Windows PowerShell's > and Notepad write it) narrowed, a unit over 0x7F as '?'.
std::string without_bom(const std::string& text) {
    if (text.compare(0, kBom.size(), kBom) == 0) return text.substr(kBom.size());
    const bool le = text.compare(0, 2, "\xFF\xFE") == 0, be = text.compare(0, 2, "\xFE\xFF") == 0;
    if (!le && !be) return text;
    std::string out;
    for (size_t i = 2; i + 1 < text.size(); i += 2) {
        const auto lo = static_cast<unsigned char>(text[le ? i : i + 1]);
        const auto hi = static_cast<unsigned char>(text[le ? i + 1 : i]);
        out += (hi == 0 && lo < 0x80) ? static_cast<char>(lo) : '?';
    }
    return out;
}

// The line is "<spaces>model<spaces>=..." in any case; value gets what
// follows the first =.
bool model_line(const std::string& line, std::string& value) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos || lower(trimmed(line.substr(0, eq))) != "model") return false;
    value = line.substr(eq + 1);
    return true;
}

}  // namespace

std::string settings_model(const std::string& text, ModelKind& kind) {
    const std::string body = without_bom(text);
    std::string       value;
    size_t            at = 0;
    while (at < body.size()) {
        const size_t end  = body.find('\n', at);
        const auto   line = body.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (model_line(line, value)) break;
        at = end == std::string::npos ? body.size() : end + 1;
    }
    value = trimmed(value);
    if (lower(value) == "1.5b") kind = ModelKind::Large15B;
    else if (lower(value) == "0.5b") kind = ModelKind::Realtime05B;
    else return "settings.txt: model=" + value + " is not 1.5B or 0.5B";
    return "";
}

std::string with_model(const std::string& text, ModelKind kind) {
    const std::string body = without_bom(text);
    std::string       out, value;
    bool              done = false;
    size_t            at   = 0;
    while (at < body.size()) {
        const size_t end  = body.find('\n', at);
        const size_t stop = end == std::string::npos ? body.size() : end;
        const auto   line = body.substr(at, stop - at);
        if (!done && model_line(line, value)) {
            out += std::string("model=") + model_label(kind);
            if (!line.empty() && line.back() == '\r') out += '\r';
            done = true;
        } else {
            out += line;
        }
        if (end != std::string::npos) out += '\n';
        at = stop + 1;
    }
    if (done) return out;
    if (!out.empty() && out.back() != '\n') out += '\n';
    out += std::string("model=") + model_label(kind) + "\n";
    return out;
}

}  // namespace stvv
