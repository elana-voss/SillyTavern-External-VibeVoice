// wav_header.cpp - reads a WAV header from memory (wav_header.hpp). Written
// here, not taken from dr_wav: dr_wav's code is compiled inside vibevoice.cpp,
// which the tests do not link, and its frame count is the header's claim.
#include "wav_header.hpp"

#include <algorithm>
#include <cstdint>

namespace stvv {

namespace {

constexpr std::uint16_t kPcm        = 1;
constexpr std::uint16_t kFloat      = 3;
constexpr std::uint16_t kExtensible = 0xFFFE;

std::uint32_t u16(const std::string& b, std::uint64_t at) {
    return static_cast<unsigned char>(b[at]) | static_cast<unsigned char>(b[at + 1]) << 8;
}

std::uint32_t u32(const std::string& b, std::uint64_t at) {
    return u16(b, at) | u16(b, at + 2) << 16;
}

}  // namespace

double wav_header_seconds(const std::string& b) {
    const std::uint64_t size = b.size();
    if (size < 12 || b.compare(0, 4, "RIFF") != 0 || b.compare(8, 4, "WAVE") != 0) return -1;
    bool          have_fmt = false;
    std::uint32_t tag = 0, channels = 0, rate = 0, align = 0;
    for (std::uint64_t pos = 12; pos + 8 <= size;) {
        const std::uint64_t len  = u32(b, pos + 4);
        const std::uint64_t body = pos + 8;
        if (b.compare(pos, 4, "fmt ") == 0) {
            if (len < 16 || body + 16 > size) return -1;
            tag      = u16(b, body);
            channels = u16(b, body + 2);
            rate     = u32(b, body + 4);
            align    = u16(b, body + 12);
            // WAVE_FORMAT_EXTENSIBLE: the format is the sub-format GUID's first two bytes.
            if (tag == kExtensible) tag = (len >= 40 && body + 26 <= size) ? u16(b, body + 24) : 0;
            have_fmt = true;
        } else if (b.compare(pos, 4, "data") == 0) {
            if (!have_fmt || (tag != kPcm && tag != kFloat) || channels == 0 || rate == 0 ||
                align == 0)
                return -1;
            const std::uint64_t bytes = std::min(len, size - body);
            return static_cast<double>(bytes / align) / rate;
        }
        pos = body + len + (len & 1);  // chunks are padded to an even size
    }
    return -1;
}

}  // namespace stvv
