// settings.hpp - settings.txt, where the start scripts keep the model: its
// first line of the form "model = 1.5B" (spaces, tabs, any case of key and
// value, a UTF-8 BOM before it, or the file in UTF-16) counts. Read and
// rewritten (as plain text) only here, by the
// server's --downloads mode (downloads.hpp); the scripts write the first one.
#pragma once

#include <string>

#include "engine.hpp"

namespace stvv {

// Sets kind from the text's first model= line; returns "" or
// "settings.txt: model=<value> is not 1.5B or 0.5B" (value as written,
// trimmed; empty when no line has model=).
std::string settings_model(const std::string& text, ModelKind& kind);

// The text with its first model= line set to "model=<kind's label>" (that
// line's own line end kept), the other lines as they were, a leading UTF-8
// BOM dropped; with no model= line, one is added at the end.
std::string with_model(const std::string& text, ModelKind kind);

}  // namespace stvv
