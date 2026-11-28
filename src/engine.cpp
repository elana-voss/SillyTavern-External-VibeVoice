// engine.cpp - the model labels engine.hpp declares (kept apart from
// vibevoice_engine.cpp so the tests link without vibevoice.cpp).
#include "engine.hpp"

namespace stvv {

const char* model_label(ModelKind kind) {
    return kind == ModelKind::Large15B ? "1.5B" : "0.5B";
}

}  // namespace stvv
