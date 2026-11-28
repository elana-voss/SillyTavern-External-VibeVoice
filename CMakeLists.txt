# SillyTavern-External-VibeVoice: st-vibevoice-server, a VibeVoice voice
# server for SillyTavern. vibevoice.cpp (pinned commit, its ggml submodule,
# libsoxr fetched by it), cpp-httplib and nlohmann/json (through vibevoice.cpp)
# come in by FetchContent, doctest too with STVV_BUILD_TESTS. Every program
# and library lands in build/bin.
#
#   cmake -B build [-DVIBEVOICE_GGML_CUDA=ON] [-DSTVV_BUILD_TESTS=ON]
#   cmake --build build -j 4 --config Release
#   cmake --install build --config Release --prefix <release folder>
cmake_minimum_required(VERSION 3.28)
# Release unless asked otherwise; set before project(), which would make
# MSVC builds Debug. A multi-config generator (Visual Studio) ignores it:
# --config Release on build and install.
if(NOT DEFINED CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type")
endif()
project(SillyTavernExternalVibeVoice VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# $<0:> keeps a multi-config generator from adding a Release/ or Debug/
# folder, so the program and every library share build/bin.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin$<0:>)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin$<0:>)
# Linux: the program finds its libraries beside it.
set(CMAKE_BUILD_RPATH "$ORIGIN")
set(CMAKE_INSTALL_RPATH "$ORIGIN")

option(STVV_BUILD_TESTS "Build the tests (a fake engine, no model)" OFF)

include(FetchContent)
# EXCLUDE_FROM_ALL: the fetched projects build only what the server links
# and install nothing (no headers, import libraries or package files).

set(VIBEVOICE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(vibevoice
    GIT_REPOSITORY https://github.com/elana-voss/vibevoice.cpp.git
    GIT_TAG        687eb5aad6d3eba6ce0e429d318ce2bb0cf2ba81
    GIT_SUBMODULES third_party/ggml
    EXCLUDE_FROM_ALL)

set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZLIB_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZSTD_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG        v0.67.0
    GIT_SHALLOW    TRUE
    EXCLUDE_FROM_ALL)

FetchContent_MakeAvailable(vibevoice httplib)

# The HTTP API and the voice folder; no model behind them, so the tests
# link it with a fake engine.
add_library(stvv_core STATIC src/engine.cpp src/server.cpp src/voices.cpp src/wav_header.cpp)
target_include_directories(stvv_core PUBLIC src)
target_link_libraries(stvv_core PUBLIC httplib::httplib nlohmann_json::nlohmann_json)

add_executable(st-vibevoice-server src/main.cpp src/vibevoice_engine.cpp)
target_link_libraries(st-vibevoice-server PRIVATE stvv_core vibevoice)

if(STVV_BUILD_TESTS)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG        v2.5.3
        GIT_SHALLOW    TRUE
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(doctest)
    enable_testing()
    add_executable(stvv-tests tests/test_main.cpp tests/test_voices.cpp tests/test_server.cpp
                   tests/test_wav_header.cpp)
    target_link_libraries(stvv-tests PRIVATE stvv_core doctest::doctest)
    add_test(NAME stvv-tests COMMAND stvv-tests)
endif()

# ---------- install: the release folder the user unpacks ----------
# bin/ the program with ggml's and soxr's libraries, soxr's LGPL-2.1 text
# beside them; licenses/ the bundled libraries' licences; the start
# scripts, the starter voices, README and LICENSE at the top.
install(TARGETS st-vibevoice-server RUNTIME DESTINATION bin)
install(DIRECTORY ${CMAKE_BINARY_DIR}/bin/ DESTINATION bin
        FILES_MATCHING PATTERN "*.dll" PATTERN "*.so" PATTERN "*.so.*")
install(DIRECTORY ${CMAKE_BINARY_DIR}/soxr/lib/ DESTINATION bin
        FILES_MATCHING PATTERN "libsoxr.so*")
install(FILES ${CMAKE_BINARY_DIR}/soxr/src/soxr_ext/COPYING.LGPL
        DESTINATION bin RENAME soxr-COPYING.LGPL.txt)
install(FILES ${vibevoice_SOURCE_DIR}/LICENSE DESTINATION licenses RENAME vibevoice.cpp-LICENSE.txt)
install(FILES ${vibevoice_SOURCE_DIR}/third_party/ggml/LICENSE
        DESTINATION licenses RENAME ggml-LICENSE.txt)
install(FILES ${httplib_SOURCE_DIR}/LICENSE DESTINATION licenses RENAME cpp-httplib-LICENSE.txt)
install(FILES ${nlohmann_json_SOURCE_DIR}/LICENSE.MIT
        DESTINATION licenses RENAME nlohmann-json-LICENSE.txt)
install(FILES scripts/start.bat scripts/start.ps1 DESTINATION .)
install(PROGRAMS scripts/start.sh DESTINATION .)
install(FILES README.md LICENSE DESTINATION .)
install(DIRECTORY voices/ DESTINATION voices)
