// main.cpp - st-vibevoice-server: loads one VibeVoice model and serves the
// HTTP API (server.hpp) until the window is closed or Ctrl+C.
//
//   st-vibevoice-server [--model 1.5B|0.5B] [--models models] [--voices voices]
//                       [--host 0.0.0.0] [--port 8095] [--log]
//   st-vibevoice-server --downloads [--model 1.5B|0.5B] [--save]
//
// --downloads loads no model: it prints what the start scripts fetch
// (downloads.hpp) and exits; --save writes --model into settings.txt.
// The start scripts run it from the server folder, so the default folders
// are relative to it: models.txt names the tokenizer and the model files
// (model_files.hpp), models/ holds them (and the 0.5B's voice-*.gguf),
// voices/ the 1.5B's WAV voices. Paths reach vibevoice.cpp's ANSI fopen:
// keep them ASCII.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

#include "downloads.hpp"
#include "model_files.hpp"
#include "server.hpp"
#include "vibevoice_engine.hpp"
#include "voices.hpp"

namespace fs = std::filesystem;

namespace {

struct Options {
    stvv::ModelKind kind   = stvv::ModelKind::Large15B;
    std::string     models = "models";
    std::string     voices = "voices";
    std::string     host   = "0.0.0.0";
    int             port   = 8095;
    bool            log    = false;  // --log: one line per spoken text
    bool            model_given = false;  // --model named
    bool            downloads   = false;  // --downloads: print the files and exit
    bool            save        = false;  // --save: with --downloads, --model into settings.txt
};

int usage(const char* why) {
    if (why) std::fprintf(stderr, "%s\n", why);
    std::fprintf(stderr,
                 "usage: st-vibevoice-server [--model 1.5B|0.5B] [--models DIR] "
                 "[--voices DIR] [--host ADDR] [--port N] [--log]\n"
                 "       st-vibevoice-server --downloads [--model 1.5B|0.5B] [--save]\n");
    return 2;
}

// Returns 0 when parsed, else the exit code.
int parse(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "-h" || a == "--help") {
            usage(nullptr);  // its code 2 is for a wrong call; help exits 1
            return 1;
        }
        if (a == "--log" || a == "--downloads" || a == "--save") {
            (a == "--log" ? o.log : a == "--downloads" ? o.downloads : o.save) = true;
            continue;
        }
        if (i + 1 >= argc) return usage(("missing value after " + a).c_str());
        const std::string v = argv[++i];
        if (a == "--model") {
            o.model_given = true;
            if (v == "1.5B" || v == "1.5b") o.kind = stvv::ModelKind::Large15B;
            else if (v == "0.5B" || v == "0.5b") o.kind = stvv::ModelKind::Realtime05B;
            else return usage(("unknown model " + v + " (1.5B or 0.5B)").c_str());
        } else if (a == "--models") {
            o.models = v;
        } else if (a == "--voices") {
            o.voices = v;
        } else if (a == "--host") {
            o.host = v;
        } else if (a == "--port") {
            char* end = nullptr;
            const long p = std::strtol(v.c_str(), &end, 10);
            if (!end || *end || p < 1 || p > 65535) return usage(("bad port " + v).c_str());
            o.port = static_cast<int>(p);
        } else {
            return usage(("unknown option " + a).c_str());
        }
    }
    return 0;
}

bool need_file(const std::string& path) {
    std::error_code ec;
    if (fs::is_regular_file(path, ec)) return true;
    std::fprintf(stderr, "missing %s: run the start script, which downloads it\n",
                 path.c_str());
    return false;
}

// --log: a line each to stdout, flushed; the console shows UTF-8 as sent.
stvv::HttpServer::LogSink log_sink() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    return [](const std::string& line) {
        std::fprintf(stdout, "%s\n", line.c_str());
        std::fflush(stdout);
    };
}

// --downloads: LF line ends on Windows too, as start.sh reads them.
int downloads(const Options& o) {
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    std::string endpoint = "https://huggingface.co";
    if (const char* e = std::getenv("HF_ENDPOINT"); e && *e) endpoint = e;
    while (!endpoint.empty() && endpoint.back() == '/') endpoint.pop_back();
    const int rc = stvv::downloads(".", endpoint,
                                   o.model_given ? std::optional(o.kind) : std::nullopt, o.save,
                                   std::cout);
    std::cout.flush();
    return rc;
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    if (const int rc = parse(argc, argv, o)) return rc;
    if (o.save && !(o.downloads && o.model_given)) return usage("--save needs --downloads and --model");
    if (o.downloads) return downloads(o);

    const bool    large = o.kind == stvv::ModelKind::Large15B;
    std::ifstream list_file("models.txt");
    if (!list_file) {
        std::fprintf(stderr, "missing models.txt: unpack the zip again\n");
        return 1;
    }
    std::ostringstream list;
    list << list_file.rdbuf();
    stvv::ModelFiles files;
    if (const std::string err = stvv::model_files(list.str(), o.kind, files); !err.empty()) {
        std::fprintf(stderr, "%s: unpack the zip again\n", err.c_str());
        return 1;
    }
    const std::string model     = (fs::path(o.models) / files.model).generic_string();
    const std::string tokenizer = (fs::path(o.models) / files.tokenizer).generic_string();
    if (!need_file(model) || !need_file(tokenizer)) return 1;

    // The port first: a second start stops before it loads a model onto the
    // card beside the running server's.
    stvv::VibeVoiceEngine engine;
    // The 0.5B's voices are its voice-*.gguf files beside the model.
    stvv::VoiceStore voices(o.kind, large ? o.voices : o.models);
    stvv::HttpServer server(engine, voices, o.log ? log_sink() : stvv::HttpServer::LogSink{});
    if (server.bind(o.host, o.port) < 0) {
        std::fprintf(stderr, "cannot listen on %s:%d (is the server already running?)\n",
                     o.host.c_str(), o.port);
        return 1;
    }

    std::printf("loading the %s model...\n", stvv::model_label(o.kind));
    std::fflush(stdout);
    if (const std::string err = engine.load(o.kind, model, tokenizer); !err.empty()) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    std::printf("VibeVoice %s ready: %zu voices, http://127.0.0.1:%d (Ctrl+C stops)\n",
                stvv::model_label(o.kind), voices.list().size(), o.port);
    std::fflush(stdout);
    return server.listen() ? 0 : 1;
}
