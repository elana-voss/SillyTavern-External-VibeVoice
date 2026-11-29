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

}  // namespace

std::string model_files(const std::string& list, ModelKind kind, ModelFiles& out) {
    out = {};
    std::istringstream rows(list);
    std::string        row;
    while (std::getline(rows, row)) {
        std::istringstream fields(row);
        std::string        need, role, repo, rev, path;
        if (!(fields >> need) || need[0] == '#') continue;
        fields >> role >> repo >> rev >> path;
        if (!same_ignoring_case(need, "all") && !same_ignoring_case(need, model_label(kind)))
            continue;
        const std::string file = path.substr(path.find_last_of('/') + 1);  // npos + 1 == 0
        if (role == "tokenizer" && out.tokenizer.empty()) out.tokenizer = file;
        if (role == "model" && out.model.empty()) out.model = file;
    }
    if (out.tokenizer.empty()) return "models.txt lists no tokenizer";
    if (out.model.empty()) return std::string("models.txt lists no ") + model_label(kind) + " model";
    return "";
}

}  // namespace stvv
