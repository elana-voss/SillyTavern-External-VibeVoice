// test_wav_header.cpp - a WAV's length from its header: PCM and float are
// measured, the data counted only as far as the bytes go; a compressed
// format, AIFF or a broken file gives -1.
#include <doctest/doctest.h>

#include "fake_engine.hpp"
#include "wav_header.hpp"

using stvv::wav_header_seconds;
using stvv::test::wav;

namespace {

// Overwrites 2 or 4 little-endian bytes of a WAV at a byte offset.
void put(std::string& w, size_t at, std::uint32_t v, int n) {
    for (int i = 0; i < n; ++i) w[at + i] = static_cast<char>(v >> (8 * i));
}

constexpr size_t kTag = 20, kDataSize = 40;  // offsets in test::wav's header

}  // namespace

TEST_CASE("a PCM WAV of 1 s measures 1 s") {
    CHECK(wav_header_seconds(wav(1)) == doctest::Approx(1.0));
    CHECK(wav_header_seconds(wav(0)) == 0.0);
}

TEST_CASE("a compressed WAV is refused, whatever length it claims") {
    std::string w = wav(1);
    put(w, kTag, 2, 2);  // MS ADPCM
    put(w, kDataSize, 0xFFFFFFFF, 4);
    CHECK(wav_header_seconds(w) == -1);
}

TEST_CASE("AIFF, RIFF without WAVE, a missing fmt and short files are refused") {
    CHECK(wav_header_seconds(std::string("FORM\x00\x00\x00\x04" "AIFF", 12)) == -1);
    std::string w = wav(1);
    w.replace(8, 4, "AVI ");
    CHECK(wav_header_seconds(w) == -1);
    w = wav(1);
    w.replace(12, 4, "junk");  // the fmt chunk renamed: data comes first
    CHECK(wav_header_seconds(w) == -1);
    CHECK(wav_header_seconds("RIFF") == -1);
    CHECK(wav_header_seconds("") == -1);
}

TEST_CASE("a data size beyond the file's bytes counts only the bytes") {
    std::string w = wav(1);
    put(w, kDataSize, 0x7FFFFFFF, 4);
    CHECK(wav_header_seconds(w) == doctest::Approx(1.0));
}

TEST_CASE("WAVE_FORMAT_EXTENSIBLE with a float sub-format is measured") {
    // fmt grows from 16 to 40 bytes: cbSize, valid bits, channel mask, GUID.
    std::string w = wav(2);
    put(w, 16, 40, 4);
    put(w, kTag, 0xFFFE, 2);
    std::string ext(24, '\0');
    ext[0] = 22;  // cbSize
    ext[8] = 3;   // the GUID's first two bytes: IEEE float
    w.insert(36, ext);
    CHECK(wav_header_seconds(w) == doctest::Approx(2.0));
    w[36 + 8] = 2;  // ADPCM inside the extensible header
    CHECK(wav_header_seconds(w) == -1);
}
