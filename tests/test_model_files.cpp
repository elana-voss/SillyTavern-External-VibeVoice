// test_model_files.cpp - the tokenizer's and the model's file names come
// from the models list, scripts/models.txt itself.
#include <doctest/doctest.h>

#include <fstream>
#include <sstream>

#include "model_files.hpp"

using namespace stvv;

namespace {

std::string shipped_list() {
    std::ifstream f(STVV_MODELS_LIST);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

}  // namespace

TEST_CASE("models.txt: each model's tokenizer and model file, by the last part of its path") {
    const std::string list = shipped_list();
    REQUIRE_FALSE(list.empty());
    ModelFiles large, small;
    CHECK(model_files(list, ModelKind::Large15B, large) == "");
    CHECK(large.tokenizer == "tokenizer.gguf");
    CHECK(large.model == "vibevoice-1.5b-q8_0.gguf");
    CHECK(model_files(list, ModelKind::Realtime05B, small) == "");
    CHECK(small.model == "vibevoice-realtime-0.5B-q8_0.gguf");
}

TEST_CASE("models.txt: a list without the model says so") {
    ModelFiles files;
    const std::string list = "# need role repo rev path bytes\r\n"
                             "all tokenizer r 0 t.gguf 1\r\n"
                             "1.5b model r 0 sub/m.gguf 2\r\n";
    CHECK(model_files(list, ModelKind::Large15B, files) == "");
    CHECK(files.model == "m.gguf");
    CHECK(model_files(list, ModelKind::Realtime05B, files) == "models.txt lists no 0.5B model");
}
