// server.cpp - the HTTP API on cpp-httplib (README "HTTP API"):
//   GET  /status  -> {"model": "1.5B", "voices": 4, "uploads": true}
//   GET  /voices  -> [{"name": "...", "voice_id": "..."}]
//   POST /render  JSON {"text", "voice"} -> audio/wav
//   POST /voices  multipart "name" + "file" (a WAV) -> 201 {"name", "voice_id"}
// Errors are JSON {"error": "..."} with 400, 404, 409 or 500, and are
// printed to the console. Every answer carries CORS headers for any origin;
// OPTIONS is answered 204. nlohmann/json reads and writes the bodies.
#include "server.hpp"

#include <cstdio>

#include <httplib.h>
#include <nlohmann/json.hpp>

namespace stvv {

namespace {

using json = nlohmann::json;

// The largest request body: an uploaded WAV of 60 s at 48 kHz stereo 32-bit
// float is about 23 MB; 64 MB leaves room for any common format.
constexpr size_t kMaxBody = 64u * 1024u * 1024u;

void send_json(httplib::Response& res, int status, const json& body) {
    res.status = status;
    res.set_content(body.dump(), "application/json");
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
                          "a voice name has 1-64 characters: ASCII letters, digits, spaces, "
                          "- and _");
    case UploadError::Exists: return send_error(res, 409, "a voice of that name exists");
    case UploadError::NotWav: return send_error(res, 400, "the file is not a WAV file");
    case UploadError::Empty: return send_error(res, 400, "the WAV file holds no sound");
    case UploadError::TooLong:
        return send_error(res, 400, "the WAV file is longer than 60 seconds");
    case UploadError::Io: return send_error(res, 500, "saving the voice failed: " + detail);
    case UploadError::Ok: break;
    }
}

}  // namespace

struct HttpServer::Impl {
    Engine&          engine;
    VoiceStore&      voices;
    ModelKind        kind;
    httplib::Server  http;

    Impl(Engine& e, VoiceStore& v, ModelKind k) : engine(e), voices(v), kind(k) {
        http.set_payload_max_length(kMaxBody);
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
        http.Options(".*", [](const httplib::Request&, httplib::Response& res) {
            res.status = 204;
        });
        http.Get("/status", [this](const httplib::Request&, httplib::Response& res) {
            send_json(res, 200,
                      json{{"model", model_label(kind)},
                           {"voices", voices.list().size()},
                           {"uploads", voices.uploads_allowed()}});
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
        if (text.find_first_not_of(" \t\r\n") == std::string::npos)
            return send_error(res, 400, "the text is empty");
        const std::optional<Voice> v = voices.find(voice);
        if (!v) return send_error(res, 404, "no voice named \"" + voice + "\"");
        const RenderResult r = engine.render(text, *v);
        if (!r.ok) return send_error(res, 500, r.error);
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

HttpServer::HttpServer(Engine& engine, VoiceStore& voices, ModelKind kind)
    : impl_(std::make_unique<Impl>(engine, voices, kind)) {}

HttpServer::~HttpServer() = default;

int HttpServer::bind(const std::string& host, int port) {
    if (port == 0) return impl_->http.bind_to_any_port(host);
    return impl_->http.bind_to_port(host, port) ? port : -1;
}

bool HttpServer::listen() { return impl_->http.listen_after_bind(); }

void HttpServer::stop() { impl_->http.stop(); }

}  // namespace stvv
