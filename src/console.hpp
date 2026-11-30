// console.hpp - the platform's console calls, so that main.cpp names none:
// UTF-8 output for --log, the code page in force before set back when the
// process ends, and LF line ends on stdout for --downloads. Outside Windows
// each is a no-op and the code page reads 0. console.cpp alone names
// <windows.h> (tests/layers.cmake).
#pragma once

namespace stvv {

// The console shows UTF-8 as sent. The output code page in force before is
// set back at every end: return from main or exit() (an atexit handler),
// Ctrl+C, Ctrl+Break and the window closed (a console control handler,
// which then lets the default one end the process as before). Without a
// console it does nothing.
void console_utf8_output();

// Sets the saved code page back now; does nothing when none is saved.
void console_restore();

// The console's output code page; 0 without a console or outside Windows.
unsigned console_output_code_page();

// stdout writes LF line ends as sent (Windows' text mode writes CRLF).
void stdout_lf_line_ends();

}  // namespace stvv
