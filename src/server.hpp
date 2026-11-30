// server.hpp - the HTTP API (README "HTTP API"): GET /status, GET /voices,
// POST /render, POST /voices, each open to any browser origin (CORS *,
// OPTIONS answered). server.cpp is the only file that names cpp-httplib.
#pragma once

#include <functional>
#include <memory>
#include <string>

#include "engine.hpp"
#include "voices.hpp"

namespace stvv {

class HttpServer {
public:
    // One call per log line (no line end); empty = no log (--log). A /render
    // logs "#n <text>" (control characters escaped) and, when it succeeded,
    // "#n <seconds> s"; errors stay with the console logger.
    using LogSink = std::function<void(const std::string&)>;
    HttpServer(Engine& engine, VoiceStore& voices, LogSink log = {});
    ~HttpServer();
    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;

    // Binds host:port (port 0: any free one); returns the port, or -1.
    int bind(const std::string& host, int port);
    // Serves until stop(); returns false when serving failed.
    bool listen();
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace stvv
