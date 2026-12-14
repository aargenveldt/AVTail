cmake_minimum_required(VERSION 3.23)
# Single source of truth for the application version ([12] GUI, Phase 1:
# "1.0.0 bis zum Abschluss der Basisentwicklung") - flows into the generated
# AVTailVersion.h, from there into VERSIONINFO and the About dialog.
project(AVTail VERSION 1.0.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Static CRT: no VC++ redistributable needs to be installed at runtime.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Minimum Windows version the binary must run on. The Windows SDK headers use
# this to hide APIs newer than the target - without it, code compiles and
# links fine but fails at runtime on the older OS ("entry point not found").
# The x86 build targets Windows 7 (see docs/Decisions.md); the x64 build has
# no such constraint and stays on a current baseline. Set per CMakePresets.json
# preset, not hardcoded here, since it differs by build.
set(AVTAIL_MIN_WINDOWS_VERSION "0x0A00" CACHE STRING
    "_WIN32_WINNT/WINVER value: gates which Win32 APIs are visible at compile time")

# Without this, add_subdirectory() mirrors each target's source path under
# the build tree (e.g. build/<preset>/src/AVTail/AVTail.exe) - put every
# executable in one place instead, matching a conventional bin/ layout.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_PDB_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# No local traces in the binaries (published builds): the PDB path in the
# debug directory is only the file name instead of the full build path, and
# /Brepro drops the time stamps (reproducible builds). Release builds are
# checked after linking (cmake/CheckNoLocalTraces.cmake, below).
if(MSVC)
    add_link_options("/PDBALTPATH:%_PDB%")
    add_compile_options("$<$<NOT:$<CONFIG:Debug>>:/Brepro>")
    add_link_options("$<$<NOT:$<CONFIG:Debug>>:/Brepro>")
endif()

find_package(pcre2 CONFIG REQUIRED)

# Each target lives in its own src/<Target>/ directory (with its own
# CMakeLists.txt) so Visual Studio's CMake Targets View lists them the way a
# multi-project solution would. src/Common holds the code AVTail and
# AVTailSmokeTests share.
add_subdirectory(src/Common)
add_subdirectory(src/AVTail)
add_subdirectory(src/AVTailSmokeTests)
add_subdirectory(src/TestDataGenerator)

# Release: fail the build if AVTail.exe contains local paths or private terms
# (environment variable AVTAIL_PRIVATE_TRACES, semicolon-separated).
if(CMAKE_BUILD_TYPE MATCHES "^(Release|MinSizeRel)$")
    add_custom_target(CheckNoLocalTraces ALL
        COMMAND ${CMAKE_COMMAND}
            -DBINARY=$<TARGET_FILE:AVTail>
            -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
            -DBINARY_DIR=${CMAKE_BINARY_DIR}
            -P ${CMAKE_SOURCE_DIR}/cmake/CheckNoLocalTraces.cmake
        DEPENDS AVTail
        COMMENT "Checking AVTail.exe for local traces"
        VERBATIM)
endif()

enable_testing()
add_test(NAME FileWindowSmokeTests COMMAND AVTailSmokeTests)
