"""make_voices.py - makes the starter voices in voices/ from the CSTR VCTK
Corpus (version 0.92, mic1 FLAC files), and checks made voices.

    python tools/make_voices.py make --flac DIR [--flac DIR ...]
        --speaker-info speaker-info.txt --out voices [--seconds 30]
        [--gap 0.6] [--first 3] [--ffmpeg ffmpeg] p341 p284 ...
    python tools/make_voices.py check [--gap 0.6] [--seconds 30] [--table FILE] voices/VCTK-*.wav

make: for each speaker, its utterances pNNN_UUU_mic1.flac (found anywhere
under the --flac folders, the corpus's wav48_silence_trimmed/ or a flat
folder) from number --first up are decoded by ffmpeg to 24 kHz mono 16-bit,
each trimmed of leading and trailing silence and joined with --gap seconds
of digital silence until the voice reaches --seconds (an utterance that
would carry it past --seconds + 2 is skipped; a voice with no utterance or
under --seconds - 5 is not written, exit code 1). Trim: 20 ms frames; a frame
is loud at an RMS of at least 3 % of the utterance's loudest frame; kept
from the first loud frame minus 50 ms to the last plus 100 ms (VCTK's
noise floor is too high for a fixed dB threshold). The file is named
VCTK-<id>-<woman|man>-<accent>.wav, the accent as speaker-info.txt writes it.

check: per WAV its format, length and every run of digital silence of
0.1 s or more (VCTK's recordings have none, so these are the joins); a WAV
fails unless it is 24 kHz mono 16-bit, --seconds - 5 to --seconds + 2 s long
(--seconds as given to make), has at least one join and every join is --gap
long (to one 20 ms frame). A wildcard in a path is expanded here (cmd and
PowerShell do not). The table goes to --table (default
check_voices.txt in the temp folder: voices/ is installed whole); prints a
summary. Exit code 0 when every WAV passed.
"""
import argparse
import array
import glob
import math
import os
import re
import subprocess
import sys
import tempfile
import wave

RATE = 24000
FRAME = RATE // 50  # 20 ms
LOUD = 0.03  # of the loudest frame's RMS
LEAD, TAIL = RATE // 20, RATE // 10  # 50 ms before, 100 ms after
BELOW, ABOVE = 5.0, 2.0  # a voice is --seconds - 5 to --seconds + 2 long


def accents(path):
    """speaker-info.txt -> {id: (woman|man, accent)}"""
    out = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            p = line.split()
            if len(p) >= 4 and re.fullmatch(r"p\d+", p[0]) and p[2] in "FM":
                out[p[0]] = ("woman" if p[2] == "F" else "man", p[3])
    return out


def utterances(dirs, speaker, first):
    """the speaker's mic1 FLACs numbered first and up, in order, each once"""
    found = {}
    pat = re.compile(rf"{speaker}_(\d+)_mic1\.flac$")
    for d in dirs:
        for root, _, files in os.walk(d):
            for name in files:
                m = pat.match(name)
                if m and int(m.group(1)) >= first:
                    found.setdefault(int(m.group(1)), os.path.join(root, name))
    return [found[k] for k in sorted(found)]


def decode(ffmpeg, path):
    raw = subprocess.run([ffmpeg, "-v", "error", "-i", path, "-ar", str(RATE), "-ac", "1",
                          "-f", "s16le", "-"], capture_output=True, check=True).stdout
    a = array.array("h")
    a.frombytes(raw[:len(raw) // 2 * 2])
    if sys.byteorder == "big":
        a.byteswap()
    return a


def trim(a):
    rms = [math.sqrt(sum(x * x for x in a[i:i + FRAME]) / FRAME)
           for i in range(0, len(a) - FRAME + 1, FRAME)]
    if not rms or max(rms) == 0:
        return a[:0]
    loud = [i for i, v in enumerate(rms) if v >= max(rms) * LOUD]
    return a[max(0, loud[0] * FRAME - LEAD):min(len(a), (loud[-1] + 1) * FRAME + TAIL)]


def make_voice(args, speaker, files):
    pcm, used = array.array("h"), 0
    gap = array.array("h", bytes(2 * round(RATE * args.gap)))
    for f in files:
        part = trim(decode(args.ffmpeg, f))
        if not part:
            continue
        add = (gap if pcm else array.array("h")) + part
        if (len(pcm) + len(add)) / RATE > args.seconds + ABOVE:
            continue
        pcm += add
        used += 1
        if len(pcm) / RATE >= args.seconds:
            break
    return pcm, used


def write_wav(path, pcm):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())


def make(args):
    info = accents(args.speaker_info)
    os.makedirs(args.out, exist_ok=True)
    bad = 0
    for s in args.speakers:
        if s not in info:
            print(f"{s}: not in {args.speaker_info}")
            bad += 1
            continue
        files = utterances(args.flac, s, args.first)
        pcm, used = make_voice(args, s, files)
        name = f"VCTK-{s}-{info[s][0]}-{info[s][1]}.wav"
        short = not pcm or len(pcm) / RATE < args.seconds - BELOW  # no or only too long utterances
        if short:
            bad += 1
        else:
            write_wav(os.path.join(args.out, name), pcm)
        print(f"{name}: {len(pcm) / RATE:.2f} s from {used} of {len(files)} utterances"
              + (" - too short, not written" if short else ""))
    return 1 if bad else 0


def silences(a, rate):
    """[(start s, length s)] of runs of zero samples at least 0.1 s long"""
    runs, start = [], None
    for i, x in enumerate(a):
        if x == 0:
            if start is None:
                start = i
        elif start is not None:
            if i - start >= rate // 10:
                runs.append((start / rate, (i - start) / rate))
            start = None
    if start is not None and len(a) - start >= rate // 10:
        runs.append((start / rate, (len(a) - start) / rate))
    return runs


def check(args):
    rows, bad, lengths = [], 0, []
    paths = [p for w in args.wavs for p in (sorted(glob.glob(w)) or [w])]  # cmd, PowerShell do not expand
    for path in paths:
        with wave.open(path, "rb") as w:
            ch, width, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
            data = w.readframes(n)
        fmt_ok = (ch, width, rate) == (1, 2, RATE)
        a = array.array("h")
        if width == 2:
            a.frombytes(data[:len(data) // 2 * 2])  # readframes returns native order
        runs = silences(a, rate) if fmt_ok else []
        secs = n / rate if rate else 0.0
        gaps_ok = bool(runs) and all(abs(length - args.gap) <= 0.02 for _, length in runs)
        ok = fmt_ok and args.seconds - BELOW <= secs <= args.seconds + ABOVE and gaps_ok
        bad += not ok
        lengths.append(secs)
        rows.append(f"{'ok' if ok else 'FAIL'}\t{os.path.basename(path)}\t{rate} Hz {ch} ch "
                    f"{8 * width} bit\t{secs:.2f} s\t{len(runs)} joins\t"
                    + " ".join(f"{s:.2f}+{g:.2f}" for s, g in runs))
    table = args.table
    with open(table, "w", encoding="utf-8") as f:
        f.write("result\tfile\tformat\tlength\tjoins\tsilence runs (start+length s)\n")
        f.write("\n".join(rows) + "\n")
    print(f"{len(rows)} voices, {len(rows) - bad} ok, {bad} failed; "
          f"{min(lengths):.2f} to {max(lengths):.2f} s; table: {table}")
    for r in rows:
        if r.startswith("FAIL"):
            print(r[:160])
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("make")
    m.add_argument("--flac", action="append", required=True, help="folder searched for the FLACs")
    m.add_argument("--speaker-info", required=True)
    m.add_argument("--out", required=True)
    m.add_argument("--seconds", type=float, default=30.0)
    m.add_argument("--gap", type=float, default=0.6)
    m.add_argument("--first", type=int, default=3, help="first utterance number used")
    m.add_argument("--ffmpeg", default="ffmpeg")
    m.add_argument("speakers", nargs="+")
    c = sub.add_parser("check")
    c.add_argument("--gap", type=float, default=0.6)
    c.add_argument("--seconds", type=float, default=30.0)
    c.add_argument("--table", default=os.path.join(tempfile.gettempdir(), "check_voices.txt"))
    c.add_argument("wavs", nargs="+")
    args = ap.parse_args()
    return make(args) if args.cmd == "make" else check(args)


if __name__ == "__main__":
    sys.exit(main())
