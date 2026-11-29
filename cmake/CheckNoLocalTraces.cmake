# Fails the build if a binary contains traces of the local build machine:
# source/build directory, user profile path, user name in a path - plus any
# private terms from the environment variable AVTAIL_PRIVATE_TRACES
# (semicolon-separated, set only on the build machine, never committed).
#
# Usage: cmake -DBINARY=<file> -DSOURCE_DIR=<dir> -DBINARY_DIR=<dir> -P CheckNoLocalTraces.cmake

if(NOT EXISTS "${BINARY}")
    message(FATAL_ERROR "CheckNoLocalTraces: ${BINARY} not found")
endif()

set(terms "${SOURCE_DIR}" "${BINARY_DIR}")
if(DEFINED ENV{USERPROFILE})
    list(APPEND terms "$ENV{USERPROFILE}")
endif()
if(DEFINED ENV{USERNAME})
    list(APPEND terms "\\Users\\$ENV{USERNAME}\\" "/Users/$ENV{USERNAME}/")
endif()
if(DEFINED ENV{AVTAIL_PRIVATE_TRACES})
    list(APPEND terms $ENV{AVTAIL_PRIVATE_TRACES})
endif()

# Each term in both slash styles, compared case-insensitively.
set(needles "")
foreach(term IN LISTS terms)
    if(term STREQUAL "")
        continue()
    endif()
    string(TOLOWER "${term}" lower)
    string(REPLACE "/" "\\" back "${lower}")
    string(REPLACE "\\" "/" forward "${lower}")
    list(APPEND needles "${back}" "${forward}")
endforeach()
list(REMOVE_DUPLICATES needles)

set(found "")
foreach(encoding IN ITEMS "" UTF-16LE)
    if(encoding STREQUAL "")
        file(STRINGS "${BINARY}" lines LENGTH_MINIMUM 3)
    else()
        file(STRINGS "${BINARY}" lines LENGTH_MINIMUM 3 ENCODING ${encoding})
    endif()
    foreach(line IN LISTS lines)
        string(TOLOWER "${line}" lower)
        foreach(needle IN LISTS needles)
            string(FIND "${lower}" "${needle}" at)
            if(NOT at EQUAL -1)
                list(APPEND found "${line}")
                break()
            endif()
        endforeach()
    endforeach()
endforeach()

if(found)
    list(REMOVE_DUPLICATES found)
    list(JOIN found "\n  " text)
    message(FATAL_ERROR "CheckNoLocalTraces: ${BINARY} contains local traces:\n  ${text}")
endif()
message(STATUS "CheckNoLocalTraces: ${BINARY} is clean")
