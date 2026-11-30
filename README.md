# SillyTavern-External-VibeVoice

Local text-to-speech server for SillyTavern, running Microsoft VibeVoice on
an NVIDIA GPU. SillyTavern connects to it through
[SillyTavern-Extension-VibeVoice](https://github.com/elana-voss/SillyTavern-Extension-VibeVoice);
its README describes the complete setup, [extension included](https://github.com/elana-voss/SillyTavern-Extension-VibeVoice#setup).

## Requirements

- NVIDIA GPU with a current driver and 4 GB VRAM (2 GB for the 0.5B model)
- CPU with AVX2
- Windows, or Linux with glibc 2.35 or later (Ubuntu 22.04, Debian 12) and
  `curl`
- 5 GB of free disk space

## Installation

1. Download the Windows or Linux zip from the
   [latest release](https://github.com/elana-voss/SillyTavern-External-VibeVoice/releases/latest).
2. Extract it. The folder's path must not contain accented or non-Latin
   characters.
3. Run `start.bat` in the extracted folder (Linux: `./start.sh`).
4. At the first start, choose a model (see [Models](#models)). It is
   downloaded once, into `models/`.

The server is ready when it prints its address, `http://127.0.0.1:8095`.
It runs until you close its window or press Ctrl+C. Next:
[install the extension in SillyTavern](https://github.com/elana-voss/SillyTavern-Extension-VibeVoice#2-install-the-extension).

## Models

| Model | VRAM | Download | Voices |
|---|---|---|---|
| 1.5B (default) | 4 GB | 3.2 GB | 16 included; you can add your own |
| 0.5B (faster) | 2 GB | 1.7 GB | Carter and Emma only |

The choice is saved. To switch, press the other model's number during the
5 seconds the server waits at each start.

## Network access

To use the server from another device, set the extension's **Server
address** to this computer's network address, for example
`http://192.168.1.20:8095`, and allow port 8095 through the firewall
(Windows: allow private networks when asked at the first start; Linux with
ufw: `sudo ufw allow 8095/tcp`). The server has no password: any device
that can reach the port can use it.

## Voices

With the 1.5B model, each `.wav` file in `voices/` is a voice, named after
the file. The 16 included voices are from the
[CSTR VCTK Corpus](https://doi.org/10.7488/ds/2645) (CC BY 4.0, credits in
`voices/CREDITS.txt`); `tools/make_voices.py` builds them from the corpus.

Add a voice through the extension (WAV, MP3 and other formats), or copy a
WAV file into `voices/`. Use a clear recording of one person speaking: 10
seconds is enough, 60 is the limit. Names may contain letters, digits,
spaces, `-` and `_`.

## If the download stops

Start the script again. It continues where it stopped, also after you
closed the window during a download.

Hugging Face, where the models come from, sometimes answers **429 Too Many
Requests**. It counts downloads without an account per internet address
over 5 minutes, so this happens when many people share one address, for
example behind a VPN. The script tells you when it happens. Wait a few
minutes and start again, or use a free Hugging Face token:

1. Create an account at https://huggingface.co. Under Settings, Access
   Tokens, create a token with "Read" access.
2. Set it before starting:
   - Windows: open a command prompt in the folder, type
     `set HF_TOKEN=hf_...` (your token), then `start.bat`. Or set `HF_TOKEN`
     once as a user environment variable.
   - Linux: `HF_TOKEN=hf_... ./start.sh`.

## Options

Options after the script name go to the server:

- `--port 9000` uses another port instead of 8095, for example
  `start.bat --port 9000`.
- `--log` prints each spoken text on one line, followed by its audio length
  in seconds.

## Technical details

### settings.txt

The model choice is stored in `settings.txt` beside the scripts, as the
line `model=1.5B` or `model=0.5B`; it can also be edited by hand. The
5-second choice at startup appears only when the script runs in a window of
its own: with its input or output redirected, or with `start.ps1
-DownloadOnly`, it loads the saved model without waiting.

### Downloads

Each file is downloaded to `<file>.part` first and renamed when complete.
The script sends `HF_TOKEN` as `Authorization: Bearer`. `HF_ENDPOINT`
replaces `https://huggingface.co` with a mirror.

To download by hand, put each file into the `models` folder under exactly
this name. The script skips files that are present with the right size.

| File | Size | Needed for |
|---|---|---|
| [tokenizer.gguf](https://huggingface.co/mudler/vibevoice.cpp-models/resolve/a67807e65e3002e187179a856e96043f75060bc9/tokenizer.gguf) | 5.9 MB | both |
| [vibevoice-1.5b-q8_0.gguf](https://huggingface.co/audio-cpp/audio.cpp-gguf/resolve/260c7cdefe0c7508190235869deae079782dd5e4/VibeVoice-1.5B-GGUF/vibevoice-1.5b-q8_0.gguf) | 3.2 GB | 1.5B |
| [vibevoice-realtime-0.5B-q8_0.gguf](https://huggingface.co/mudler/vibevoice.cpp-models/resolve/a67807e65e3002e187179a856e96043f75060bc9/vibevoice-realtime-0.5B-q8_0.gguf) | 1.7 GB | 0.5B |
| [voice-en-Carter_man.gguf](https://huggingface.co/mudler/vibevoice.cpp-models/resolve/a67807e65e3002e187179a856e96043f75060bc9/voice-en-Carter_man.gguf) | 8.5 MB | 0.5B |
| [voice-en-Emma.gguf](https://huggingface.co/mudler/vibevoice.cpp-models/resolve/a67807e65e3002e187179a856e96043f75060bc9/voice-en-Emma.gguf) | 6.6 MB | 0.5B |

### HTTP API

Every answer allows any browser origin (CORS `*`, `OPTIONS` answered with
204). Errors are JSON `{"error": "..."}` with status 400, 404, 409, 413 (a
request over 64 MB), 500 or 503.

| Request | Answer |
|---|---|
| `GET /status` | `{"model": "1.5B", "voices": 16, "uploads": true, "max_request_bytes": 67108864, "max_waiting_renders": 3, "max_voice_seconds": 60, "max_name_chars": 64}`: the largest request in bytes, the renders that may wait, the longest added voice in seconds, the longest voice name |
| `GET /voices` | `[{"name": "VCTK-p231-woman-English", "voice_id": "VCTK-p231-woman-English"}, ...]` |
| `POST /render`, JSON `{"text": "...", "voice": "<voice_id>"}` | `audio/wav` |
| `POST /voices`, multipart form: field `name`, file `file` (WAV) | 201 `{"name": "...", "voice_id": "..."}` |

One render runs at a time; up to three more wait, and a render beyond those
is answered 503 (busy, try again later). A client that closes the
connection during a render cancels it: no audio, the GPU free for the next.
A text holding a NUL character is answered 400.

Adding a voice answers 400 under the 0.5B, for a bad name, or for a file
that is not a WAV, holds no sound or is over 60 seconds; and 409 when the
name exists. Example:

```
curl -X POST http://127.0.0.1:8095/render -H "Content-Type: application/json" \
     -d '{"text": "Hello there.", "voice": "VCTK-p284-man-Scottish"}' -o hello.wav
curl -F name=Alice -F file=@alice.wav http://127.0.0.1:8095/voices
```

### Build from source

CMake 3.28 or later, a C++17 compiler, and for the graphics card the CUDA
toolkit. vibevoice.cpp (at a pinned commit, with its ggml and libsoxr),
cpp-httplib and nlohmann/json are fetched by CMake. The configurations
are presets in `CMakePresets.json`.

```
cmake --preset release
cmake --build --preset release
cmake --install build --config Release --prefix <folder>
```

The tests (no model, no graphics card): `cmake --preset test`,
`cmake --build --preset test`, `ctest --preset test`.

`<folder>` then holds the scripts, `models.txt` (the files each model
needs: repository, revision, size; only the server reads it, the start
scripts download by its `--downloads` lines), `bin/` with the server and
its libraries, `voices/` and `licenses/`. `st-vibevoice-server --downloads
[--model 1.5B|0.5B] [--save]` prints the sizes, the saved model, the other
model's key and missing GB, and each file's URL, name and bytes.

`-DSTVV_BUILD_TESTS=ON` builds `stvv-tests` (no model needed);
`ctest --test-dir build` runs it and the layers check, as GitHub does at
every push. `python tools/download_check.py --install <folder> --models DIR
--large FILE [--script start.sh|start.ps1]` checks a start script's download (start.sh
when not named) against a local fake of Hugging Face: resume, 429, 401,
symlink, lowercase, list, crlf.

### What the zip bundles

Unpacked, the program takes about 1.0 GB on Windows and 1.1 GB on Linux,
mostly NVIDIA's cuBLASLt. Beside the server in `bin/`:

- ggml (`ggml*.dll`, `libggml*.so`): runs the model on the graphics card.
- NVIDIA's CUDA runtime, cuBLAS and cuBLASLt (`cudart64_12.dll`,
  `cublas64_12.dll`, `cublasLt64_12.dll`; `libcudart.so.12`,
  `libcublas.so.12`, `libcublasLt.so.12`): no CUDA install needed, only the
  NVIDIA driver.
- libsoxr (`soxr.dll`, `libsoxr.so*`): resamples an added voice to 24 kHz.
- Windows: Microsoft's Visual C++ runtime (`msvcp140.dll`,
  `vcruntime140.dll`, `vcruntime140_1.dll`, and `vcomp140.dll`, its OpenMP
  runtime, with which ggml spreads work over the CPU cores): the server runs
  without Microsoft's Visual C++ Redistributable installed.

## Licences

This server: MIT (`LICENSE`). vibevoice.cpp, ggml, cpp-httplib and
nlohmann/json: MIT, texts in `licenses/`. libsoxr: LGPL-2.1,
`bin/soxr-COPYING.LGPL.txt`. CUDA runtime, cuBLAS and cuBLASLt: NVIDIA's
licence, `licenses/NVIDIA-CUDA-LICENSE.txt`. Visual C++ runtime (OpenMP
included): Microsoft's redistributable code. Starter voices: CC BY 4.0,
`voices/CREDITS.txt`. The model files are downloaded from Hugging Face under
their own terms.
