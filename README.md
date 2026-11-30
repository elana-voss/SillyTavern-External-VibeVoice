# SillyTavern-External-VibeVoice

A local voice server for [SillyTavern](https://github.com/SillyTavern/SillyTavern):
it speaks chat messages with Microsoft's VibeVoice model on your own NVIDIA
graphics card, through [vibevoice.cpp](https://github.com/elana-voss/vibevoice.cpp).
SillyTavern talks to it through the extension
[SillyTavern-Extension-VibeVoice](https://github.com/elana-voss/SillyTavern-Extension-VibeVoice), which lists the server's
voices in a dropdown and adds new voices from a WAV file.

## Install

1. Download the zip for your system (Windows or Linux) from this repo's
   Releases page and unpack it into a folder of your choice. The path should
   hold only ASCII characters (no umlauts or accents). The download is
   about 0.7 GB on Windows and 0.8 GB on Linux; unpacked, about 1.0 GB and
   1.1 GB, mostly NVIDIA's cuBLASLt. It needs an NVIDIA graphics card with
   its driver and a CPU with AVX2; on Linux glibc 2.35 or later (Ubuntu
   22.04, Debian 12 or later).
2. Start it: `start.bat` on Windows (double-click), `./start.sh` on Linux.
3. The first start asks for the model:
   - **1.5B** (default): the better voice; any WAV file of a few seconds of
     speech can be a voice. Download 3.2 GB; uses about 4 GB of graphics
     memory.
   - **0.5B**: faster, its two built-in voices only (Carter, Emma); adding a
     voice is refused. Download 1.7 GB; uses about 2 GB of graphics memory.

   The answer is saved in `settings.txt` beside the scripts; change the line
   `model=1.5B` or `model=0.5B` there to switch. One model runs at a time.
4. The script downloads what the model needs into `models/`, with a bar
   showing percent and time left, then starts the server. It runs until you
   close the window (or press Ctrl+C) and listens on port 8095:
   `http://127.0.0.1:8095` on this computer, `http://<this computer's
   address>:8095` from other devices on your home network, such as a phone.
   For another device to reach it, the firewall must let port 8095 through:
   on Windows, allow the server when Windows asks at its first start
   (private networks); on Linux with a firewall, open the port (for example
   `sudo ufw allow 8095/tcp`).
5. Install the extension in SillyTavern: Extensions (the cubes icon),
   Install extension, enter
   `https://github.com/elana-voss/SillyTavern-Extension-VibeVoice`, Install.
   Then open TTS in Extensions, choose **VibeVoice** under Select TTS Provider
   and tick Enabled. Its Server address is `http://127.0.0.1:8095`; on another
   device, enter this computer's address instead.

Options after the script name go to the server, for example
`start.bat --port 9000`. `--log` prints each spoken text on one line, then
its audio length in seconds. The server answers any device that can reach the
port; it has no password.

## Downloads

Downloads stop and resume: each file goes to `<file>.part` first and is
renamed when complete. If a download is cut off or you close the window,
start the script again and it continues where it stopped.

Hugging Face allows downloads without an account, but counts requests per
address over 5 minutes; when many people share one address (some providers,
a VPN), it can answer **429 Too Many Requests**. The script then says so;
wait a few minutes and start again, or use a token:

1. Create a free account at https://huggingface.co and a token with
   "Read" access (Settings, Access Tokens).
2. Set it before starting:
   - Windows: `set HF_TOKEN=hf_...` in a command prompt, then `start.bat`
     from that prompt (or set it once as a user environment variable).
   - Linux: `HF_TOKEN=hf_... ./start.sh`.

The script sends it as `Authorization: Bearer`. `HF_ENDPOINT` replaces
`https://huggingface.co` with a mirror.

### Manual download

Put each file into the `models` folder beside the scripts, under exactly
this name; the script skips files that are present with the right size.

| File | Size | Needed for |
|---|---|---|
| [tokenizer.gguf](https://huggingface.co/mudler/vibevoice.cpp-models/resolve/a67807e65e3002e187179a856e96043f75060bc9/tokenizer.gguf) | 5.9 MB | both |
| [vibevoice-1.5b-q8_0.gguf](https://huggingface.co/audio-cpp/audio.cpp-gguf/resolve/260c7cdefe0c7508190235869deae079782dd5e4/VibeVoice-1.5B-GGUF/vibevoice-1.5b-q8_0.gguf) | 3.2 GB | 1.5B |
| [vibevoice-realtime-0.5B-q8_0.gguf](https://huggingface.co/mudler/vibevoice.cpp-models/resolve/a67807e65e3002e187179a856e96043f75060bc9/vibevoice-realtime-0.5B-q8_0.gguf) | 1.7 GB | 0.5B |
| [voice-en-Carter_man.gguf](https://huggingface.co/mudler/vibevoice.cpp-models/resolve/a67807e65e3002e187179a856e96043f75060bc9/voice-en-Carter_man.gguf) | 8.5 MB | 0.5B |
| [voice-en-Emma.gguf](https://huggingface.co/mudler/vibevoice.cpp-models/resolve/a67807e65e3002e187179a856e96043f75060bc9/voice-en-Emma.gguf) | 6.6 MB | 0.5B |

## Voices

With the 1.5B, every file ending in `.wav` in `voices/` is a voice, named
after the file. Four starter voices from the VCTK corpus come with it (two
women, two men; credit in `voices/CREDITS.txt`). Add your own by the
extension's Add voice, or copy a WAV file into `voices/`; the server lists
it at the next request. A voice is a clear
recording of one speaker, at most 60 seconds (about 10 seconds is enough);
its name holds only ASCII letters, digits, spaces, `-` and `_`.

## HTTP API

Every answer allows any browser origin (CORS `*`, `OPTIONS` answered with
204). Errors are JSON `{"error": "..."}` with status 400, 404, 409, 413 (a request over 64 MB),
500 or 503.

| Request | Answer |
|---|---|
| `GET /status` | `{"model": "1.5B", "voices": 4, "uploads": true, "max_request_bytes": 67108864, "max_waiting_renders": 3, "max_voice_seconds": 60, "max_name_chars": 64}`: the largest request in bytes, the renders that may wait, the longest added voice in seconds, the longest voice name |
| `GET /voices` | `[{"name": "VCTK-p225-woman", "voice_id": "VCTK-p225-woman"}, ...]` |
| `POST /render`, JSON `{"text": "...", "voice": "<voice_id>"}` | `audio/wav` |
| `POST /voices`, multipart form: field `name`, file `file` (WAV) | 201 `{"name": "...", "voice_id": "..."}` |

One render runs at a time; up to three more wait, and a render beyond
those is answered 503 (busy, try again later). A client that closes
the connection during a render cancels it: no audio, the GPU free for the
next. A text holding a NUL
character is answered 400. Adding a voice answers 400 under the
0.5B, for a bad name, a file that is not a WAV, holds no sound or is over
60 seconds, and 409 when the name exists. Example:

```
curl -X POST http://127.0.0.1:8095/render -H "Content-Type: application/json" \
     -d '{"text": "Hello there.", "voice": "VCTK-p226-man"}' -o hello.wav
curl -F name=Alice -F file=@alice.wav http://127.0.0.1:8095/voices
```

## Build from source

CMake 3.28 or later, a C++17 compiler, and for the graphics card the CUDA
toolkit. vibevoice.cpp (at a pinned commit, with its ggml and libsoxr),
cpp-httplib and nlohmann/json are fetched by CMake.

```
cmake -B build -DVIBEVOICE_GGML_CUDA=ON
cmake --build build -j 4 --config Release
cmake --install build --config Release --prefix <folder>
```

`<folder>` then holds the scripts, `models.txt` (the files each model needs:
repository, revision, size; the start scripts download by it, the server
takes the model's and tokenizer's names from it), `bin/` with the server and
its libraries, `voices/` and `licenses/`. `-DSTVV_BUILD_TESTS=ON` builds
`stvv-tests` (no model needed); `ctest --test-dir build` runs it and the
layers check, as GitHub does at every push. `python tools/download_check.py
--models DIR --large FILE [--script start.sh|start.ps1]` checks a start
script's download (start.sh when not named) against a local fake of Hugging
Face: resume, 429, 401, symlink, lowercase, list, crlf.

## What the zip bundles

Beside the server in `bin/`:

- ggml (`ggml*.dll`, `libggml*.so`): runs the model on the graphics card.
- NVIDIA's CUDA runtime, cuBLAS and cuBLASLt (`cudart64_12.dll`,
  `cublas64_12.dll`, `cublasLt64_12.dll`; `libcudart.so.12`,
  `libcublas.so.12`, `libcublasLt.so.12`): no CUDA install needed, only the
  NVIDIA driver.
- libsoxr (`soxr.dll`, `libsoxr.so*`): resamples an added voice to 24 kHz.
- Windows: Microsoft's Visual C++ runtime (`msvcp140.dll`,
  `vcruntime140.dll`, `vcruntime140_1.dll`, and `vcomp140.dll`, its OpenMP
  runtime, with which ggml spreads work over the CPU cores): the server runs without
  Microsoft's Visual C++ Redistributable installed.

## Licences

This server: MIT (`LICENSE`). vibevoice.cpp, ggml, cpp-httplib and
nlohmann/json: MIT, texts in `licenses/`. libsoxr: LGPL-2.1,
`bin/soxr-COPYING.LGPL.txt`. CUDA runtime, cuBLAS and cuBLASLt: NVIDIA's licence,
`licenses/NVIDIA-CUDA-LICENSE.txt`. Visual C++ runtime (OpenMP included): Microsoft's
redistributable code. Starter voices: CC BY 4.0, `voices/CREDITS.txt`. The
model files are downloaded from Hugging Face under their own terms.
