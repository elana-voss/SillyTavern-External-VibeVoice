# SillyTavern-External-VibeVoice: st-vibevoice-server, a VibeVoice voice
# server for SillyTavern. vibevoice.cpp (pinned commit, its ggml submodule,
# libsoxr fetched by it), cpp-httplib and nlohmann/json come in by
# FetchContent, each pinned by commit or hash, doctest too with
# STVV_BUILD_TESTS. Every program and library lands in build/bin. The test
# "layers" fails when a source file names a library outside the file that
# wraps it (tests/layers.cmake). Our targets (stvv_core, the server,
# stvv-tests) build with warnings on (stvv_warnings), as errors with
# STVV_WARNINGS_AS_ERRORS. The configurations are presets
# (CMakePresets.json): release (CUDA), release-zip (release.yml), test.
#
#   cmake --preset release
#   cmake --build --preset release
#   cmake --install build --config Release --prefix <release folder>
cmake_minimum_required(VERSION 3.28)
# Release unless asked otherwise; set before project(), which would make
# MSVC builds Debug. A multi-config generator (Visual Studio) ignores it:
# --config Release on build and install.
if(NOT DEFINED CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type")
endif()
project(SillyTavernExternalVibeVoice VERSION 0.1.3 LANGUAGES C CXX)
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
option(STVV_WARNINGS_AS_ERRORS "Our targets' warnings fail the build (the test preset)" OFF)

# Warnings on for our own targets only; the fetched projects build with
# their own flags, and SYSTEM keeps their headers' warnings out of ours.
function(stvv_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
        # C4996 off: it calls standard getenv and fopen unsafe; their _s
        # forms exist only on MSVC, and the code builds on GCC too.
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
    set_target_properties(${target} PROPERTIES COMPILE_WARNING_AS_ERROR ${STVV_WARNINGS_AS_ERRORS})
endfunction()

include(FetchContent)
# EXCLUDE_FROM_ALL: the fetched projects build only what the server links
# and install nothing (no headers, import libraries or package files).
# SYSTEM: their headers raise no warnings in our targets.

set(VIBEVOICE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(vibevoice
    GIT_REPOSITORY https://github.com/elana-voss/vibevoice.cpp.git
    GIT_TAG        3f06600ac7e37f94cee99debaa809c6d6b01c4ce
    GIT_SUBMODULES third_party/ggml
    SYSTEM EXCLUDE_FROM_ALL)

set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZLIB_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZSTD_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG        7800c3dc5b33285cbb18baa5998de4ff7ef63515  # v0.67.0
    SYSTEM EXCLUDE_FROM_ALL)

# server.cpp's JSON. Declared before vibevoice.cpp, whose own declaration of
# the same archive then yields to this one.
FetchContent_Declare(nlohmann_json
    URL      https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    SYSTEM EXCLUDE_FROM_ALL)

FetchContent_MakeAvailable(nlohmann_json vibevoice httplib)

# The HTTP API and the voice folder; no model behind them, so the tests
# link it with a fake engine. cpp-httplib and nlohmann/json stay private to
# it: server.cpp alone names them.
add_library(stvv_core STATIC src/server.cpp src/voices.cpp src/wav_header.cpp
            src/model_files.cpp src/settings.cpp src/downloads.cpp src/console.cpp)
target_include_directories(stvv_core PUBLIC src)
target_link_libraries(stvv_core PRIVATE httplib::httplib nlohmann_json::nlohmann_json)

add_executable(st-vibevoice-server src/main.cpp src/vibevoice_engine.cpp)
target_link_libraries(st-vibevoice-server PRIVATE stvv_core vibevoice)
stvv_warnings(stvv_core)
stvv_warnings(st-vibevoice-server)

if(STVV_BUILD_TESTS)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG        2d0a9359a60c51affe2a9bebb1be1dca47868151  # v2.5.3
        SYSTEM EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(doctest)
    enable_testing()
    add_executable(stvv-tests tests/test_main.cpp tests/test_voices.cpp tests/test_server.cpp
                   tests/test_wav_header.cpp tests/test_model_files.cpp
                   tests/test_downloads.cpp tests/test_console.cpp)
    # test_model_files reads the shipped list itself.
    target_compile_definitions(stvv-tests PRIVATE
                               STVV_MODELS_LIST="${CMAKE_SOURCE_DIR}/scripts/models.txt")
    # The server's tests talk HTTP and JSON to it.
    target_link_libraries(stvv-tests PRIVATE stvv_core doctest::doctest httplib::httplib
                          nlohmann_json::nlohmann_json)
    stvv_warnings(stvv-tests)
    add_test(NAME stvv-tests COMMAND stvv-tests)
    add_test(NAME layers COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR}/src
             -P ${CMAKE_SOURCE_DIR}/tests/layers.cmake)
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
install(FILES scripts/start.bat scripts/start.ps1 scripts/models.txt DESTINATION .)
install(PROGRAMS scripts/start.sh DESTINATION .)
install(FILES README.md LICENSE DESTINATION .)
install(DIRECTORY voices/ DESTINATION voices)
