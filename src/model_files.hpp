// model_files.hpp - which files in models/ are the tokenizer and the model
// for a model kind, read from models.txt: the one list of the files each
// model needs (scripts/models.txt here, beside the start scripts in the zip),
// which the start scripts download by. A row: need role repo rev path bytes;
// need is "all", "1.5B" or "0.5B" (any case), the file is path's last part.
#pragma once

#include <string>

#include "engine.hpp"

namespace stvv {

struct ModelFiles {
    std::string tokenizer;
    std::string model;
};

// Fills out from the list's text; returns "" when the tokenizer and the
// model for kind are both listed, else what is missing.
std::string model_files(const std::string& list, ModelKind kind, ModelFiles& out);

}  // namespace stvv
