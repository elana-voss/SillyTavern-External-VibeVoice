"""Tests of make_voices.py: synthetic WAVs in a temporary folder, no ffmpeg."""
import argparse
import array
import contextlib
import io
import os
import sys
import tempfile
import unittest
import wave
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_voices as mv  # noqa: E402


def voice(parts, gap=0.6, rate=24000):
    """parts seconds of non-zero samples joined by gap seconds of zeros"""
    pcm = array.array("h")
    for i, p in enumerate(parts):
        if i:
            pcm.extend([0] * round(rate * gap))
        pcm.extend([1000 + (j % 50) for j in range(round(rate * p))])
    return pcm


def put(path, pcm):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(mv.RATE)
        w.writeframes(pcm.tobytes())


def run_check(wavs, tmp, gap=0.6, seconds=30.0):
    args = argparse.Namespace(wavs=wavs, gap=gap, seconds=seconds,
                              table=os.path.join(tmp, "table.txt"))
    with contextlib.redirect_stdout(io.StringIO()):
        return mv.check(args)


class MakeVoices(unittest.TestCase):
    def setUp(self):
        self._t = tempfile.TemporaryDirectory()
        self.tmp = self._t.name
        self.addCleanup(self._t.cleanup)

    def test_check_requires_joins_of_the_gap_length(self):
        short_gap = os.path.join(self.tmp, "a.wav")
        put(short_gap, voice([9, 9, 9], gap=0.05))
        self.assertEqual(run_check([short_gap], self.tmp), 1)
        no_join = os.path.join(self.tmp, "b.wav")
        put(no_join, voice([28]))
        self.assertEqual(run_check([no_join], self.tmp), 1)
        good = os.path.join(self.tmp, "c.wav")
        put(good, voice([9, 9, 9]))
        self.assertEqual(run_check([good], self.tmp), 0)

    def test_check_expands_a_wildcard_itself(self):
        put(os.path.join(self.tmp, "VCTK-x.wav"), voice([9, 9, 9]))
        self.assertEqual(run_check([os.path.join(self.tmp, "VCTK-*.wav")], self.tmp), 0)

    def test_check_takes_the_length_from_seconds(self):
        for secs, parts in ((20.0, [7, 7, 6]), (40.0, [13, 13, 13])):
            p = os.path.join(self.tmp, f"s{int(secs)}.wav")
            put(p, voice(parts))
            self.assertEqual(run_check([p], self.tmp, seconds=secs), 0, secs)

    def test_make_writes_no_voice_without_an_utterance(self):
        info = os.path.join(self.tmp, "info.txt")
        with open(info, "w", encoding="utf-8") as f:
            f.write("p341 23 F American\n")
        args = argparse.Namespace(speaker_info=info, out=os.path.join(self.tmp, "out"),
                                  flac=[os.path.join(self.tmp, "none")], first=3, seconds=5.0,
                                  gap=0.6, ffmpeg="ffmpeg", speakers=["p341"])
        with contextlib.redirect_stdout(io.StringIO()):
            code = mv.make(args)
        self.assertEqual(code, 1)
        self.assertEqual(os.listdir(args.out), [])

    def test_wav_round_trips_samples_on_a_big_endian_host(self):
        pcm = array.array("h", [1, 256, -2, 1000])
        p = os.path.join(self.tmp, "r.wav")
        with mock.patch.object(sys, "byteorder", "big"):
            mv.write_wav(p, pcm)
            with wave.open(p, "rb") as w:
                back = w.readframes(w.getnframes())
        self.assertEqual(back, pcm.tobytes())


if __name__ == "__main__":
    unittest.main()
