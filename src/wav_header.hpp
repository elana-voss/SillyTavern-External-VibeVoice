// wav_header.hpp - the length of a WAV file read from its header alone, so an
// upload is refused before anything decodes it: a header may claim more
// sound than the file holds (an ADPCM "fact" chunk, an AIFF frame count),
// and a decoder sizes its buffers by that claim.
#pragma once

#include <string>

namespace stvv {

// Seconds of sound in a RIFF/WAVE file of PCM or IEEE float samples (also as
// WAVE_FORMAT_EXTENSIBLE), from its fmt chunk and its data chunk, the data
// counted only as far as the bytes go. -1 for anything else (no RIFF/WAVE,
// a compressed format, a missing or broken chunk, RF64, W64, AIFF).
double wav_header_seconds(const std::string& bytes);

}  // namespace stvv
