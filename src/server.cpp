// server.cpp - the HTTP API on cpp-httplib (README "HTTP API"):
//   GET  /status  -> {"model": "1.5B", "voices": 4, "uploads": true,
//                     "max_request_bytes", "max_waiting_renders",
//                     "max_voice_seconds", "max_name_chars"} (the limits below)
//   GET  /voices  -> [{"name": "...", "voice_id": "..."}]
//   POST /render  JSON {"text", "voice"} -> audio/wav; a client closing the
//                 connection cancels the render (499 printed to the console)
//   POST /voices  multipart "name" + "file" (a WAV) -> 201 {"name", "voice_id"}
// Errors are JSON {"error": "..."} with 400, 404, 409, 413, 499, 500 or 503
// (more than kMaxRenders renders at once), and are
// printed to the console. Every answer carries CORS headers for any origin;
// OPTIONS is answered 204. nlohmann/json reads and writes the bodies.
#include "server.hpp"

#include <atomic>
#include <cstdio>
#include <string>
#include <utility>

#include <httplib.h>
#include <nlohmann/json.hpp>

#include "wav_header.hpp"

namespace stvv {

namespace {

using json = nlohmann::json;

// The largest request body: an uploaded WAV of 60 s at 48 kHz stereo 32-bit
// float is about 23 MB; 64 MB leaves room for any common format.
constexpr size_t kMaxBodyMB = 64;
constexpr size_t kMaxBody = kMaxBodyMB * 1024u * 1024u;

// The most renders the server takes at once (one runs, the rest wait); more
// are answered 503, so waiting renders never hold every worker thread and
// /status and /voices still answer.
constexpr int kMaxRenders = 4;

// Counts one render in for as long as it lives, a throw included; now is the
// count with it.
struct Counted {
    std::atomic<int>& count;
    const int         now;
    explicit Counted(std::atomic<int>& c) : count(c), now(++c) {}
    ~Counted() { --count; }
    Counted(const Counted&) = delete;
    Counted& operator=(const Counted&) = delete;
};

void send_json(httplib::Response& res, int status, const json& body) {
    res.status = status;
    // A message from the system or vibevoice.cpp may not be UTF-8: replace
    // such bytes rather than throw.
    res.set_content(body.dump(-1, ' ', false, json::error_handler_t::replace),
                    "application/json");
}

void send_error(httplib::Response& res, int status, const std::string& message) {
    send_json(res, status, json{{"error", message}});
}

json voice_json(const Voice& v) { return json{{"name", v.name}, {"voice_id", v.name}}; }

// The status and message the user sees for a refused upload.
void send_upload_error(httplib::Response& res, UploadError e, const std::string& detail) {
    switch (e) {
    case UploadError::NeedsLargeModel:
        return send_error(res, 400,
                          "adding a voice needs the 1.5B model; the 0.5B has only its two "
                          "built-in voices (choose the model in settings.txt)");
    case UploadError::BadName:
        return send_error(res, 400,
                          "a voice name has 1-" + std::to_string(kMaxNameChars) +
                              " characters: ASCII letters, digits, spaces, - and _");
    case UploadError::Exists: return send_error(res, 409, "a voice of that name exists");
    case UploadError::NotWav: return send_error(res, 400, "the file is not a WAV file");
    case UploadError::Empty: return send_error(res, 400, "the WAV file holds no sound");
    case UploadError::TooLong:
        return send_error(res, 400, "the WAV file is longer than " +
                                            std::to_string(kMaxVoiceSeconds) + " seconds");
    case UploadError::Io: return send_error(res, 500, "saving the voice failed: " + detail);
    case UploadError::Ok: break;
    }
}

// The text on one line: newline, CR and tab as \n, \r, \t, other control
// characters (and DEL) as \xNN; everything else, UTF-8 too, as it is.
std::string escape_controls(const std::string& s) {
    std::string out;
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (u < 0x20 || u == 0x7f) {
            char b[8];
            std::snprintf(b, sizeof b, "\\x%02X", u);
            out += b;
        } else out += c;
    }
    return out;
}

}  // namespace

struct HttpServer::Impl {
    Engine&          engine;
    VoiceStore&      voices;
    httplib::Server  http;
    std::atomic<int> renders{0};  // renders running or waiting
    std::atomic<int> logged{0};   // the number of the last logged text
    LogSink          log;

    Impl(Engine& e, VoiceStore& v, LogSink l) : engine(e), voices(v), log(std::move(l)) {
        http.set_payload_max_length(kMaxBody);
        // A second server must fail to bind the port, not share it:
        // cpp-httplib sets SO_REUSEPORT on Linux and SO_REUSEADDR on Windows,
        // and either lets a second socket bind. Windows gets the port alone;
        // Linux keeps SO_REUSEADDR, which there only allows a quick restart.
        http.set_socket_options([](socket_t sock) {
#ifdef _WIN32
            httplib::set_socket_opt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
#else
            httplib::set_socket_opt(sock, SOL_SOCKET, SO_REUSEADDR, 1);
#endif
        });
        http.set_default_headers({
            {"Access-Control-Allow-Origin", "*"},
            {"Access-Control-Allow-Methods", "GET, POST, OPTIONS"},
            {"Access-Control-Allow-Headers", "Content-Type, Authorization"},
            {"Access-Control-Max-Age", "86400"},
        });
        http.set_logger([](const httplib::Request& req, const httplib::Response& res) {
            if (res.status < 400) return;
            std::fprintf(stderr, "%s %s -> %d %s\n", req.method.c_str(), req.path.c_str(),
                         res.status, res.body.c_str());
        });
        http.set_exception_handler(
            [](const httplib::Request&, httplib::Response& res, std::exception_ptr ep) {
                std::string what = "unknown error";
                try {
                    if (ep) std::rethrow_exception(ep);
                } catch (const std::exception& ex) {
                    what = ex.what();
                } catch (...) {
                    // what stays "unknown error"
                }
                send_error(res, 500, what);
            });
        // cpp-httplib's own refusals (no such route, a body over kMaxBody)
        // come without a body: give them the JSON error every answer has.
        http.set_error_handler([](const httplib::Request& req, httplib::Response& res) {
            if (!res.body.empty()) return httplib::Server::HandlerResponse::Unhandled;
            std::string what = httplib::status_message(res.status);
            if (res.status == 404) what = "no such route: " + req.method + " " + req.path;
            if (res.status == 413) what = "the request is larger than " + std::to_string(kMaxBodyMB) + " MB";
            send_error(res, res.status, what);
            return httplib::Server::HandlerResponse::Handled;
        });
        http.Options(".*", [](const httplib::Request&, httplib::Response& res) {
            res.status = 204;
        });
        http.Get("/status", [this](const httplib::Request&, httplib::Response& res) {
            send_json(res, 200,
                      json{{"model", model_label(voices.kind())},
                           {"voices", voices.list().size()},
                           {"uploads", voices.uploads_allowed()},
                           {"max_request_bytes", kMaxBody},
                           {"max_waiting_renders", kMaxRenders - 1},
                           {"max_voice_seconds", kMaxVoiceSeconds},
                           {"max_name_chars", kMaxNameChars}});
        });
        http.Get("/voices", [this](const httplib::Request&, httplib::Response& res) {
            json out = json::array();
            for (const Voice& v : voices.list()) out.push_back(voice_json(v));
            send_json(res, 200, out);
        });
        http.Post("/render", [this](const httplib::Request& req, httplib::Response& res) {
            render(req, res);
        });
        http.Post("/voices", [this](const httplib::Request& req, httplib::Response& res) {
            upload(req, res);
        });
    }

    void render(const httplib::Request& req, httplib::Response& res) {
        const json body = json::parse(req.body, nullptr, /*allow_exceptions=*/false);
        if (!body.is_object() || !body.contains("text") || !body["text"].is_string() ||
            !body.contains("voice") || !body["voice"].is_string())
            return send_error(res, 400, "send JSON {\"text\": \"...\", \"voice\": \"...\"}");
        const std::string text  = body["text"].get<std::string>();
        const std::string voice = body["voice"].get<std::string>();
        const int         number = log ? ++logged : 0;
        if (log) log("#" + std::to_string(number) + " " + escape_controls(text));
        if (text.find_first_not_of(" \t\r\n") == std::string::npos)
            return send_error(res, 400, "the text is empty");
        // vibevoice.cpp takes a C string: a NUL would cut the text there.
        if (text.find('\0') != std::string::npos)
            return send_error(res, 400, "the text holds a NUL character");
        const std::optional<Voice> v = voices.find(voice);
        if (!v) return send_error(res, 404, "no voice named \"" + voice + "\"");
        const Counted counted(renders);
        if (counted.now > kMaxRenders)
            return send_error(res, 503,
                              "the server is busy: " + std::to_string(kMaxRenders) +
                                  " renders are running or waiting; try again later");
        // A client that closed the connection (ST's Stop, a chat change) cancels it.
        const RenderResult r =
            engine.render(text, *v, [&req] { return req.is_connection_closed(); });
        // Nobody reads the answer; the logger prints it to the console.
        if (r.cancelled) return send_error(res, 499, r.error);
        if (!r.ok) return send_error(res, 500, r.error);
        if (log) {
            char secs[32];
            std::snprintf(secs, sizeof secs, "%.1f", wav_header_seconds(r.wav));
            log("#" + std::to_string(number) + " " + secs + " s");
        }
        res.status = 200;
        res.set_content(r.wav, "audio/wav");
    }

    void upload(const httplib::Request& req, httplib::Response& res) {
        if (!voices.uploads_allowed())
            return send_upload_error(res, UploadError::NeedsLargeModel, "");
        if (!req.is_multipart_form_data() || !req.form.has_field("name") ||
            !req.form.has_file("file"))
            return send_error(res, 400,
                              "send multipart/form-data with a field \"name\" and a WAV "
                              "file \"file\"");
        const std::string name = req.form.get_field("name");
        std::string detail;
        const UploadError e = voices.add(name, req.form.get_file("file").content, engine, &detail);
        if (e != UploadError::Ok) return send_upload_error(res, e, detail);
        send_json(res, 201, voice_json(Voice{name, ""}));
    }
};

HttpServer::HttpServer(Engine& engine, VoiceStore& voices, LogSink log)
    : impl_(std::make_unique<Impl>(engine, voices, std::move(log))) {}

HttpServer::~HttpServer() = default;

int HttpServer::bind(const std::string& host, int port) {
    if (port == 0) return impl_->http.bind_to_any_port(host);
    return impl_->http.bind_to_port(host, port) ? port : -1;
}

bool HttpServer::listen() { return impl_->http.listen_after_bind(); }

void HttpServer::stop() { impl_->http.stop(); }

}  // namespace stvv
