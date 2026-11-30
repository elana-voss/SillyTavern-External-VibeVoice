// model_files.hpp - models.txt, the one list of the files each model needs
// (scripts/models.txt here, beside the start scripts in the zip), read only
// here: by the server for the tokenizer's and the model's file names, and by
// its --downloads mode (downloads.hpp) for what the start scripts fetch. A row:
// need role repo rev path bytes, split by spaces or tabs; need is "all",
// "1.5B" or "0.5B" (any case), the file in models/ is path's last part. Rows
// starting with # and empty rows (also with Windows line ends) are skipped.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "engine.hpp"

namespace stvv {

struct ListRow {
    std::string   need, role, repo, rev, path;
    std::uint64_t bytes = 0;
    std::string   file() const { return path.substr(path.find_last_of('/') + 1); }  // npos + 1 == 0
    bool          for_model(ModelKind kind) const;  // need is "all" or kind's label
    bool          only_for(ModelKind kind) const;   // need is kind's label
};

// Fills rows from the list's text; returns "" or, for a row without a size
// in bytes, "models.txt: no size in bytes in: <row>".
std::string read_list(const std::string& list, std::vector<ListRow>& rows);

struct ModelFiles {
    std::string tokenizer;
    std::string model;
};

// Fills out from the list's text; returns "" when the tokenizer and the
// model for kind are both listed, else what is missing.
std::string model_files(const std::string& list, ModelKind kind, ModelFiles& out);

}  // namespace stvv
