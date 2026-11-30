// downloads.hpp - the server's --downloads mode: what the start scripts
// (start.ps1, start.sh) need to ask for the model and fetch its files, from
// models.txt (model_files.hpp) and settings.txt (settings.hpp), so that the
// scripts keep only the question, the 5-second key wait and curl. Lines,
// fields split by one space:
//   size <model> <GB>          each model's whole download, for the question
//   model <model>              the model: --model, else settings.txt's
//   other <model> <key> [<GB>] the other model, its key (1 for 1.5B, 2 for
//                              0.5B) and what its download would fetch now
//                              (absent files less their .part); no GB when 0
//   saved yes|no               with save: whether settings.txt took the model
//   file <url> <name> <bytes>  each file the model needs, in models.txt's order
// Without settings.txt and --model only the size lines. GB: bytes / 1e9 with
// one decimal.
#pragma once

#include <filesystem>
#include <optional>
#include <ostream>
#include <string>

#include "engine.hpp"

namespace stvv {

// Writes the lines for the folder root (models.txt, settings.txt, models/);
// endpoint, every trailing / dropped, replaces https://huggingface.co in the
// URLs. With save, model is first written into settings.txt. Returns 0, or 1
// after one line saying what is wrong with models.txt or settings.txt.
int downloads(const std::filesystem::path& root, std::string endpoint,
              std::optional<ModelKind> model, bool save, std::ostream& out);

}  // namespace stvv
