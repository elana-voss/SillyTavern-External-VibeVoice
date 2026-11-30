// test_downloads.cpp - settings.txt read and rewritten, and the --downloads
// lines the start scripts read (downloads.hpp), in a temp folder.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "downloads.hpp"
#include "fake_engine.hpp"
#include "model_files.hpp"
#include "settings.hpp"

using namespace stvv;
using stvv::test::TempDir;

namespace {

void write(const std::filesystem::path& p, const std::string& text) {
    std::ofstream(p, std::ios::binary) << text;
}

std::string read(const std::filesystem::path& p) {
    std::ifstream      f(p, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

std::string run(const TempDir& d, std::optional<ModelKind> model = std::nullopt, bool save = false,
                int want_rc = 0) {
    std::ostringstream out;
    CHECK(downloads(d.path, "http://h", model, save, out) == want_rc);
    return out.str();
}

const char* kList = "# need role repo rev path bytes\r\n"
                    "\r\n"
                    "all tokenizer r/t 1 t.gguf 1000\r\n"
                    "1.5b model r/m 2 sub/big.gguf 3000000000\r\n"
                    "0.5B model r/t 1 small.gguf 1700000000\r\n"
                    "0.5B voice r/t 1 v.gguf 20000000\r\n";

}  // namespace

TEST_CASE("settings.txt: the first model= line in any spacing and case, a BOM before it") {
    ModelKind k = ModelKind::Large15B;
    CHECK(settings_model("model=0.5B\n", k) == "");
    CHECK(k == ModelKind::Realtime05B);
    CHECK(settings_model("\xEF\xBB\xBF Model\t= 1.5b \r\nmodel=0.5B\r\n", k) == "");
    CHECK(k == ModelKind::Large15B);
    CHECK(settings_model("voice=x\nmodel=1.5B extra\n", k) ==
          "settings.txt: model=1.5B extra is not 1.5B or 0.5B");
    CHECK(settings_model("modelx=0.5B\n", k) == "settings.txt: model= is not 1.5B or 0.5B");
}

TEST_CASE("settings.txt rewritten: its first model= line only, line ends kept, the BOM dropped") {
    CHECK(with_model("\xEF\xBB\xBFx=1\r\n model = 1.5B\r\nmodel=1.5B\nlast", ModelKind::Realtime05B) ==
          "x=1\r\nmodel=0.5B\r\nmodel=1.5B\nlast");
    CHECK(with_model("x=1", ModelKind::Large15B) == "x=1\nmodel=1.5B\n");
}

TEST_CASE("models.txt: a row without a size in bytes is named as written") {
    std::vector<ListRow> rows;
    CHECK(read_list("all tokenizer r 1 t.gguf\r\n", rows) ==
          "models.txt: no size in bytes in: all tokenizer r 1 t.gguf");
    CHECK(read_list(kList, rows) == "");
    CHECK(rows.size() == 4);
}

TEST_CASE("--downloads: the shipped list's sizes are the question's 3.2 and 1.7 GB") {
    TempDir d;
    std::filesystem::copy_file(STVV_MODELS_LIST, d.path / "models.txt");
    CHECK(run(d) == "size 1.5B 3.2\nsize 0.5B 1.7\n");
}

TEST_CASE("--downloads: the saved model's files and what the other one would fetch") {
    TempDir d;
    write(d.path / "models.txt", kList);
    write(d.path / "settings.txt", "model=1.5B\n");
    std::filesystem::create_directories(d.path / "models");
    write(d.path / "models" / "small.gguf.part", std::string(100, 'x'));  // the voice is absent too
    CHECK(run(d) == "size 1.5B 3.0\nsize 0.5B 1.7\nmodel 1.5B\nother 0.5B 2 1.7\n"
                    "file http://h/r/t/resolve/1/t.gguf t.gguf 1000\n"
                    "file http://h/r/m/resolve/2/sub/big.gguf big.gguf 3000000000\n");
    write(d.path / "models" / "small.gguf", "");
    write(d.path / "models" / "v.gguf", "");
    CHECK(run(d).find("other 0.5B 2\n") != std::string::npos);  // nothing to fetch: no GB
}

TEST_CASE("--downloads --model --save: settings.txt takes the model, the lines say so") {
    TempDir d;
    write(d.path / "models.txt", kList);
    write(d.path / "settings.txt", "model=1.5B\r\n");
    const std::string out = run(d, ModelKind::Realtime05B, true);
    CHECK(out.find("model 0.5B\nother 1.5B 1 3.0\nsaved yes\nfile http://h/r/t/resolve/1/t.gguf") !=
          std::string::npos);
    CHECK(read(d.path / "settings.txt") == "model=0.5B\r\n");
}

TEST_CASE("--downloads: a broken settings.txt or a missing models.txt is one line and code 1") {
    TempDir d;
    CHECK(run(d, std::nullopt, false, 1) == "models.txt is missing: unpack the zip again.\n");
    write(d.path / "models.txt", kList);
    write(d.path / "settings.txt", "model=2B\n");
    CHECK(run(d, std::nullopt, false, 1) == "settings.txt: model=2B is not 1.5B or 0.5B\n");
}

TEST_CASE("--downloads --save: a read-only settings.txt is 'saved no', the lines still come") {
    TempDir d;
    write(d.path / "models.txt", kList);
    const auto settings = d.path / "settings.txt";
    write(settings, "model=1.5B\n");
    namespace fs = std::filesystem;
    fs::permissions(settings, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                    fs::perm_options::remove);
    const std::string out = run(d, ModelKind::Realtime05B, true);
    fs::permissions(settings, fs::perms::owner_write, fs::perm_options::add);  // TempDir removes it
    CHECK(out.find("model 0.5B\nother 1.5B 1 3.0\nsaved no\nfile ") != std::string::npos);
    CHECK(read(settings) == "model=1.5B\n");
}

TEST_CASE("settings.txt in UTF-16 (PowerShell 5.1's >, Notepad) is read and rewritten as text") {
    const auto utf16 = [](const std::string& s, bool le) {
        std::string out = le ? "\xFF\xFE" : "\xFE\xFF";
        for (const char c : s) out += le ? std::string{c, '\0'} : std::string{'\0', c};
        return out;
    };
    ModelKind k = ModelKind::Large15B;
    CHECK(settings_model(utf16("model=0.5B\r\n", true), k) == "");
    CHECK(k == ModelKind::Realtime05B);
    CHECK(settings_model(utf16("Model = 1.5B\r\n", false), k) == "");
    CHECK(k == ModelKind::Large15B);
    CHECK(with_model(utf16("x=1\r\nmodel=1.5B\r\n", true), ModelKind::Realtime05B) == "x=1\r\nmodel=0.5B\r\n");
}

TEST_CASE("--downloads --save: a failed write leaves settings.txt as it was") {
    TempDir d;
    write(d.path / "models.txt", kList);
    write(d.path / "settings.txt", "model=1.5B\n");
    std::filesystem::create_directories(d.path / "settings.txt.new");  // the new file cannot be written
    CHECK(run(d, ModelKind::Realtime05B, true).find("saved no\n") != std::string::npos);
    CHECK(read(d.path / "settings.txt") == "model=1.5B\n");
}

TEST_CASE("--downloads: every trailing / of the endpoint goes; GB rounds a tie to even, as awk") {
    TempDir d;
    write(d.path / "models.txt", "1.5B model r/m 2 m.gguf 1000\n0.5B model r/t 1 s.gguf 1250000000\n");
    write(d.path / "settings.txt", "model=1.5B\n");
    std::ostringstream out;
    CHECK(downloads(d.path, "http://h//", std::nullopt, false, out) == 0);
    CHECK(out.str().find("other 0.5B 2 1.2\nfile http://h/r/m/resolve/2/m.gguf m.gguf 1000\n") !=
          std::string::npos);
}
