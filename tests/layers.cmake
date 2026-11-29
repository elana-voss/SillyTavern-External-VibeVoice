# layers.cmake - the test "layers": each library is named only in the file
# that wraps it. cpp-httplib and nlohmann/json only in server.cpp;
# vibevoice.cpp's headers (vibevoice.h, vibevoice_capi.h) only in
# vibevoice_engine.*. Fails naming each file that breaks a rule.
#
#   cmake -DSRC=<repo>/src -P tests/layers.cmake

# rule name | pattern (a CMake regex) | the file names allowed to match
set(rules
    "cpp-httplib|#include[ \t]*[<\"]httplib|httplib::|^server\\.cpp$"
    "nlohmann/json|#include[ \t]*[<\"]nlohmann/|nlohmann::|^server\\.cpp$"
    "vibevoice.cpp|#include[ \t]*[<\"]vibevoice(_capi)?\\.h[\">]|^vibevoice_engine\\.[ch]pp$")

file(GLOB files "${SRC}/*.cpp" "${SRC}/*.hpp")
if(NOT files)
    message(FATAL_ERROR "layers: no source files in ${SRC}")
endif()
set(breaches "")
foreach(rule IN LISTS rules)
    # the last field is the allowed files; the first the name; between, the pattern
    string(REGEX MATCH "^[^|]+" name "${rule}")
    string(REGEX MATCH "[^|]+$" allowed "${rule}")
    string(LENGTH "${name}|" start)
    string(LENGTH "${rule}" total)
    string(LENGTH "|${allowed}" tail)
    math(EXPR len "${total} - ${start} - ${tail}")
    string(SUBSTRING "${rule}" ${start} ${len} pattern)
    foreach(f IN LISTS files)
        get_filename_component(base "${f}" NAME)
        if(base MATCHES "${allowed}")
            continue()
        endif()
        file(STRINGS "${f}" hits REGEX "${pattern}")
        if(hits)
            list(APPEND breaches "${base} names ${name}")
        endif()
    endforeach()
endforeach()
if(breaches)
    list(JOIN breaches "; " text)
    message(FATAL_ERROR "layers: ${text}")
endif()
message(STATUS "layers: every library only in its own file")
