// test_console.cpp - --log's UTF-8 console: the code page in force before is
// set back. Runs only on a console whose code page is not UTF-8 already
// (else it could not tell); skipped by its name elsewhere, outside Windows
// too (no console code page there).
#include <doctest/doctest.h>

#include "console.hpp"

namespace {
constexpr unsigned kUtf8 = 65001;
bool cannot_tell() {
    const unsigned cp = stvv::console_output_code_page();
    return cp == 0 || cp == kUtf8;
}
}  // namespace

TEST_CASE("console: UTF-8 for --log, the code page before set back" *
          doctest::skip(cannot_tell())) {
    const unsigned before = stvv::console_output_code_page();
    stvv::console_utf8_output();
    CHECK(stvv::console_output_code_page() == kUtf8);
    stvv::console_restore();
    CHECK(stvv::console_output_code_page() == before);
    stvv::console_restore();  // a second call keeps it
    CHECK(stvv::console_output_code_page() == before);
}
