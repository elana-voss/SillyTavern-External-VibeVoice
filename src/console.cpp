// console.cpp - the console's code page and stdout's line ends (console.hpp);
// the only file that names <windows.h>.
#include "console.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <fcntl.h>
#include <io.h>
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>

namespace stvv {
namespace {

std::atomic<UINT> g_saved{0};  // the code page to set back; 0: none saved

void restore_at_exit() { console_restore(); }

// Runs on its own thread at Ctrl+C, Ctrl+Break or the window closed.
BOOL WINAPI on_console_event(DWORD) {
    console_restore();
    return FALSE;  // the default handler ends the process, as before
}

}  // namespace

void console_utf8_output() {
    const UINT before = GetConsoleOutputCP();
    if (before == 0) return;  // no console
    static bool hooked = false;
    if (!hooked) {
        hooked = true;
        // A failed atexit leaves Ctrl+C's restore; the program goes on.
        if (std::atexit(restore_at_exit) != 0) std::fprintf(stderr, "console: no atexit slot\n");
        // A failed handler leaves atexit's restore; nothing else to do.
        (void)SetConsoleCtrlHandler(on_console_event, TRUE);
    }
    UINT none = 0;
    g_saved.compare_exchange_strong(none, before);  // the first code page stays saved
    // Failing, the console shows text in its own code page, as before --log.
    (void)SetConsoleOutputCP(CP_UTF8);
}

void console_restore() {
    if (const UINT saved = g_saved.exchange(0)) {
        // Nothing to do if it fails: the process is ending.
        (void)SetConsoleOutputCP(saved);
    }
}

unsigned console_output_code_page() { return GetConsoleOutputCP(); }

void stdout_lf_line_ends() {
    // Fails only on a bad descriptor; stdout then writes CRLF as before.
    (void)_setmode(_fileno(stdout), _O_BINARY);
}

}  // namespace stvv

#else

namespace stvv {
void console_utf8_output() {}
void console_restore() {}
unsigned console_output_code_page() { return 0; }
void stdout_lf_line_ends() {}
}  // namespace stvv

#endif
