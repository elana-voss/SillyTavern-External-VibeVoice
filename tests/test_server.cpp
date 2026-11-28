// test_server.cpp - the HTTP API against a fake engine: each route, each
// refusal and what the user is told, CORS. A real server on a free port.
#include <doctest/doctest.h>

#include <httplib.h>
#include <nlohmann/json.hpp>

#include <thread>

#include "fake_engine.hpp"
#include "server.hpp"

using namespace stvv;
using stvv::test::FakeEngine;
using stvv::test::TempDir;
using json = nlohmann::json;

namespace {

// A server on 127.0.0.1 with a voice folder holding "Anna" and "Ben".
struct Running {
    TempDir     dir;
    FakeEngine  engine;
    VoiceStore  voices;
    HttpServer  server;
    int         port;
    std::thread thread;

    explicit Running(ModelKind kind = ModelKind::Large15B)
        : voices(kind, dir.str()), server(engine, voices, kind) {
        const bool large = kind == ModelKind::Large15B;
        dir.touch(large ? "Anna.wav" : "voice-Anna.gguf");
        dir.touch(large ? "Ben.wav" : "voice-Ben.gguf");
        port = server.bind("127.0.0.1", 0);
        REQUIRE(port > 0);
        thread = std::thread([this] { server.listen(); });
    }
    ~Running() {
        server.stop();
        thread.join();
    }
    httplib::Client client() const { return httplib::Client("127.0.0.1", port); }
};

httplib::Result render(Running& r, const std::string& body) {
    return r.client().Post("/render", body, "application/json");
}

httplib::Result upload(Running& r, const std::string& name, const std::string& wav) {
    httplib::UploadFormDataItems items = {{"name", name, "", ""},
                                          {"file", wav, "v.wav", "audio/wav"}};
    return r.client().Post("/voices", items);
}

std::string error_of(const httplib::Result& res) {
    return json::parse(res->body).at("error").get<std::string>();
}

}  // namespace

TEST_CASE("GET /status gives the model and the voice count") {
    Running r;
    auto res = r.client().Get("/status");
    REQUIRE(res);
    CHECK(res->status == 200);
    const json j = json::parse(res->body);
    CHECK(j["model"] == "1.5B");
    CHECK(j["voices"] == 2);
    CHECK(j["uploads"] == true);
    CHECK(res->get_header_value("Access-Control-Allow-Origin") == "*");
}

TEST_CASE("GET /voices lists name and voice_id") {
    Running r(ModelKind::Realtime05B);
    auto res = r.client().Get("/voices");
    REQUIRE(res);
    CHECK(res->body == R"([{"name":"Anna","voice_id":"Anna"},{"name":"Ben","voice_id":"Ben"}])");
}

TEST_CASE("OPTIONS preflight is answered 204 and allows Authorization") {
    Running r;
    auto res = r.client().Options("/render");
    REQUIRE(res);
    CHECK(res->status == 204);
    CHECK(res->get_header_value("Access-Control-Allow-Origin") == "*");
    CHECK(res->get_header_value("Access-Control-Allow-Headers").find("Authorization") !=
          std::string::npos);
}

TEST_CASE("POST /render answers audio/wav with the engine's WAV") {
    Running r;
    auto res = render(r, R"({"text":"Hello there.","voice":"Ben"})");
    REQUIRE(res);
    CHECK(res->status == 200);
    CHECK(res->get_header_value("Content-Type") == "audio/wav");
    CHECK(res->body == "RIFFfake");
    CHECK(r.engine.last_text == "Hello there.");
    CHECK(r.engine.last_voice_path == r.dir.str() + "/Ben.wav");
}

TEST_CASE("POST /render: the engine's failure reaches the user as 500 with its reason") {
    Running r;
    r.engine.next = RenderResult{false, "", "rendering failed (code 3): out of memory"};
    auto res = render(r, R"({"text":"Hi","voice":"Anna"})");
    REQUIRE(res);
    CHECK(res->status == 500);
    CHECK(error_of(res) == "rendering failed (code 3): out of memory");
}

TEST_CASE("POST /render refuses an unknown voice, bad JSON and empty text") {
    Running r;
    auto res = render(r, R"({"text":"Hi","voice":"Zoe"})");
    CHECK(res->status == 404);
    CHECK(error_of(res) == "no voice named \"Zoe\"");
    res = render(r, R"({"text":"Hi","voice":"../Anna"})");
    CHECK(res->status == 404);
    res = render(r, "not json");
    CHECK(res->status == 400);
    res = render(r, R"({"text":5,"voice":"Anna"})");
    CHECK(res->status == 400);
    res = render(r, R"({"text":"  ","voice":"Anna"})");
    CHECK(res->status == 400);
    CHECK(error_of(res) == "the text is empty");
}

TEST_CASE("POST /voices saves a WAV and lists it") {
    Running r;
    auto res = upload(r, "Cara", "RIFF....");
    REQUIRE(res);
    CHECK(res->status == 201);
    CHECK(res->body == R"({"name":"Cara","voice_id":"Cara"})");
    CHECK(json::parse(r.client().Get("/status")->body)["voices"] == 3);
}

TEST_CASE("POST /voices: each refusal and what the user is told") {
    Running r;
    auto res = upload(r, "Anna", "RIFF....");
    CHECK(res->status == 409);
    CHECK(error_of(res) == "a voice of that name exists");
    res = upload(r, "..\\x", "RIFF....");
    CHECK(res->status == 400);
    CHECK(error_of(res).find("a voice name has") == 0);
    r.engine.seconds = -1;
    res = upload(r, "Cara", "garbage");
    CHECK(res->status == 400);
    CHECK(error_of(res) == "the file is not a WAV file");
    r.engine.seconds = 0;
    res = upload(r, "Cara", "RIFF");
    CHECK(error_of(res) == "the WAV file holds no sound");
    r.engine.seconds = 61;
    res = upload(r, "Cara", "RIFF");
    CHECK(res->status == 400);
    CHECK(error_of(res) == "the WAV file is longer than 60 seconds");
    res = r.client().Post("/voices", "{}", "application/json");
    CHECK(res->status == 400);
}

TEST_CASE("POST /voices under the 0.5B says the 1.5B is needed") {
    Running r(ModelKind::Realtime05B);
    auto res = upload(r, "Cara", "RIFF....");
    REQUIRE(res);
    CHECK(res->status == 400);
    CHECK(error_of(res).find("needs the 1.5B model") != std::string::npos);
}
