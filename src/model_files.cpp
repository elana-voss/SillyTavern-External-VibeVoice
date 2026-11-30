// model_files.cpp - see model_files.hpp.
#include "model_files.hpp"

#include <sstream>

namespace stvv {

namespace {

bool same_ignoring_case(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; };
        if (lower(a[i]) != lower(b[i])) return false;
    }
    return true;
}

bool all_digits(const std::string& s) {
    if (s.empty() || s.size() > 19) return false;  // 19 digits fit in 64 bits
    for (const char c : s)
        if (c < '0' || c > '9') return false;
    return true;
}

}  // namespace

bool ListRow::for_model(ModelKind kind) const {
    return same_ignoring_case(need, "all") || only_for(kind);
}

bool ListRow::only_for(ModelKind kind) const { return same_ignoring_case(need, model_label(kind)); }

std::string read_list(const std::string& list, std::vector<ListRow>& rows) {
    rows.clear();
    std::istringstream lines(list);
    std::string        line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream fields(line);
        ListRow            r;
        std::string        bytes;
        if (!(fields >> r.need) || r.need[0] == '#') continue;
        fields >> r.role >> r.repo >> r.rev >> r.path >> bytes;
        if (!all_digits(bytes)) return "models.txt: no size in bytes in: " + line;
        r.bytes = std::stoull(bytes);
        rows.push_back(r);
    }
    return "";
}

std::string model_files(const std::string& list, ModelKind kind, ModelFiles& out) {
    out = {};
    std::vector<ListRow> rows;
    if (std::string err = read_list(list, rows); !err.empty()) return err;
    for (const ListRow& r : rows) {
        if (!r.for_model(kind)) continue;
        if (r.role == "tokenizer" && out.tokenizer.empty()) out.tokenizer = r.file();
        if (r.role == "model" && out.model.empty()) out.model = r.file();
    }
    if (out.tokenizer.empty()) return "models.txt lists no tokenizer";
    if (out.model.empty()) return std::string("models.txt lists no ") + model_label(kind) + " model";
    return "";
}

}  // namespace stvv
