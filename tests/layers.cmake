# layers.cmake - the test "layers": each library is named only in the file
# that wraps it. cpp-httplib and nlohmann/json only in server.cpp;
# vibevoice.cpp's headers (vibevoice.h, vibevoice_capi.h) only in
# vibevoice_engine.*; <windows.h> only in console.cpp. Fails naming each
# file and line that breaks a rule.
#
#   cmake -DSRC=<repo>/src -P tests/layers.cmake
#
# A -P script inherits no policies: the project's minimum sets them here, so
# if(IN_LIST) (CMP0057) works under CMake 3.x as under 4.x.

cmake_minimum_required(VERSION 3.28)
file(GLOB files "${SRC}/*.cpp" "${SRC}/*.hpp")
if(NOT files)
    message(FATAL_ERROR "layers: no source files in ${SRC}")
endif()
set(breaches 0)

# only(<what> <regex> <allowed file>...): a line matching <regex> only there.
function(only what regex)
    foreach(f IN LISTS files)
        get_filename_component(base "${f}" NAME)
        if(base IN_LIST ARGN)
            continue()
        endif()
        file(STRINGS "${f}" hits REGEX "${regex}")
        foreach(h IN LISTS hits)
            message(STATUS "breach: ${what} outside ${ARGN}: ${base}: ${h}")
            math(EXPR breaches "${breaches} + 1")
        endforeach()
    endforeach()
    set(breaches ${breaches} PARENT_SCOPE)
endfunction()

only(cpp-httplib "#include[ \t]*[<\"]httplib|httplib::" server.cpp)
only(nlohmann/json "#include[ \t]*[<\"]nlohmann/|nlohmann::" server.cpp)
only(vibevoice.cpp "#include[ \t]*[<\"]vibevoice(_capi)?\\.h[\">]"
     vibevoice_engine.cpp vibevoice_engine.hpp)
only(windows.h "#include[ \t]*[<\"][Ww]indows\\.h[\">]" console.cpp)

if(breaches GREATER 0)
    message(FATAL_ERROR "layers: ${breaches} line(s) break the layer rule")
endif()
message(STATUS "layers: every library only in its own file")
