// downloads.cpp - see downloads.hpp.
#include "downloads.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

#include "model_files.hpp"
#include "settings.hpp"

namespace fs = std::filesystem;

namespace stvv {

namespace {

bool read_file(const fs::path& path, std::string& text) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream s;
    s << f.rdbuf();
    text = s.str();
    return true;
}

std::string gb(std::uint64_t bytes) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(bytes) / 1e9);
    return buf;
}

// A file's size, a symbolic link measured by its target; 0 when absent.
std::uint64_t size_of(const fs::path& path) {
    std::error_code ec;
    const auto      n = fs::file_size(path, ec);
    return ec ? 0 : n;
}

ModelKind other_of(ModelKind kind) {
    return kind == ModelKind::Large15B ? ModelKind::Realtime05B : ModelKind::Large15B;
}

// What a download of kind's own files fetches now: each absent file less its
// .part (a .part over the size is started again; a wrong-size file is the
// download's error, not counted here).
std::uint64_t missing(const fs::path& models, const std::vector<ListRow>& rows, ModelKind kind) {
    std::uint64_t sum = 0;
    for (const ListRow& r : rows) {
        std::error_code ec;
        if (!r.only_for(kind) || fs::exists(models / r.file(), ec)) continue;
        std::uint64_t part = size_of(models / (r.file() + ".part"));
        if (part > r.bytes) part = 0;
        sum += r.bytes - part;
    }
    return sum;
}

// Writes text to path through path.new and a rename, so a failed write
// leaves the file as it was; a read-only file is not replaced (on Linux too,
// where a rename would). Whether the file now holds the text.
bool saved(const fs::path& path, const std::string& text) {
    std::error_code ec;
    const auto      st = fs::status(path, ec);
    if (!ec && fs::exists(st) && (st.permissions() & fs::perms::owner_write) == fs::perms::none) return false;
    fs::path new_path = path;
    new_path += ".new";
    {
        std::ofstream f(new_path, std::ios::binary | std::ios::trunc);
        if (!f.is_open()) return false;
        f << text;
        f.close();
        if (!f) {
            fs::remove(new_path, ec);  // a part written; when it cannot go, the save failed already
            return false;
        }
    }
    fs::rename(new_path, path, ec);
    if (!ec) return true;
    fs::remove(new_path, ec);  // as above
    return false;
}

}  // namespace

int downloads(const fs::path& root, std::string endpoint, std::optional<ModelKind> model,
              bool save, std::ostream& out) {
    while (!endpoint.empty() && endpoint.back() == '/') endpoint.pop_back();
    std::string list;
    if (!read_file(root / "models.txt", list)) {
        out << "models.txt is missing: unpack the zip again.\n";
        return 1;
    }
    std::vector<ListRow> rows;
    if (const std::string err = read_list(list, rows); !err.empty()) {
        out << err << "\n";
        return 1;
    }
    std::ostringstream lines;  // written only when nothing is wrong
    for (const ModelKind k : {ModelKind::Large15B, ModelKind::Realtime05B}) {
        std::uint64_t all = 0;
        for (const ListRow& r : rows)
            if (r.for_model(k)) all += r.bytes;
        lines << "size " << model_label(k) << " " << gb(all) << "\n";
    }

    const fs::path settings_path = root / "settings.txt";
    std::string    settings;
    const bool     have_settings = read_file(settings_path, settings);
    if (!model && !have_settings) {
        out << lines.str();
        return 0;
    }
    if (!model) {
        ModelKind kind{};
        if (const std::string err = settings_model(settings, kind); !err.empty()) {
            out << err << "\n";
            return 1;
        }
        model = kind;
    }
    const ModelKind other = other_of(*model);
    const auto      fetch = missing(root / "models", rows, other);
    lines << "model " << model_label(*model) << "\n";
    lines << "other " << model_label(other) << " " << (other == ModelKind::Large15B ? "1" : "2")
        << (fetch > 0 ? " " + gb(fetch) : "") << "\n";
    if (save) lines << "saved " << (saved(settings_path, with_model(settings, *model)) ? "yes" : "no") << "\n";
    for (const ListRow& r : rows)
        if (r.for_model(*model))
            lines << "file " << endpoint << "/" << r.repo << "/resolve/" << r.rev << "/" << r.path << " "
                << r.file() << " " << r.bytes << "\n";
    out << lines.str();
    return 0;
}

}  // namespace stvv
