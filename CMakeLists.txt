cmake_minimum_required(VERSION 3.23)
project(AVTail LANGUAGES CXX)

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

find_package(pcre2 CONFIG REQUIRED)

add_executable(AVTail WIN32
    src/main.cpp
    src/FileWindow.h
    src/FileWindow.cpp
    src/LongPath.h
    src/LongPath.cpp
    src/Logging.h
    src/Logging.cpp
    src/FileWatchHandler.h
    src/FileWatchHandler.cpp
    src/TextDecoder.h
    src/TextDecoder.cpp
    src/FileViewManager.h
    src/FileViewManager.cpp
    src/TextViewControl.h
    src/TextViewControl.cpp
    src/SmokeTests.h
    src/SmokeTests.cpp
    resources/AVTail.rc
)

# rc.exe doesn't report the files an .rc includes (RT_MANIFEST etc.) the way
# cl.exe reports #includes, so Ninja/Make can't discover on its own that
# AVTail.rc depends on app.manifest - without this, editing only the manifest
# silently leaves a stale embedded copy until something else forces a
# from-scratch rebuild.
set_source_files_properties(resources/AVTail.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/app.manifest"
)

# The manifest is embedded via resources/AVTail.rc instead of letting the
# linker generate/merge its own - otherwise both end up as resource ID 1
# (RT_MANIFEST) and the link fails with "duplicate resource".
target_link_options(AVTail PRIVATE "/MANIFEST:NO")

target_compile_definitions(AVTail PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=${AVTAIL_MIN_WINDOWS_VERSION}
    WINVER=${AVTAIL_MIN_WINDOWS_VERSION}
)

# Windows 7's loader rejects an EXE whose PE header declares a newer minimum
# OS version than the machine it runs on. The linker default is already safe
# for a current baseline, so this only needs to be pinned down for the Windows
# 7 target.
if(AVTAIL_MIN_WINDOWS_VERSION STREQUAL "0x0601")
    target_link_options(AVTail PRIVATE "/SUBSYSTEM:WINDOWS,6.01")
endif()

target_link_libraries(AVTail PRIVATE PCRE2::8BIT)

# Console-subsystem runner for the FileWindow/LongPath smoke tests (see
# src/SmokeTestMain.cpp) - gives a scriptable exit code instead of requiring
# a debugger to read AVTail.exe's OutputDebugStringW log. Does not need
# PCRE2, so it is not linked here.
add_executable(AVTailSmokeTests
    src/SmokeTestMain.cpp
    src/FileWindow.h
    src/FileWindow.cpp
    src/LongPath.h
    src/LongPath.cpp
    src/Logging.h
    src/Logging.cpp
    src/FileWatchHandler.h
    src/FileWatchHandler.cpp
    src/TextDecoder.h
    src/TextDecoder.cpp
    src/FileViewManager.h
    src/FileViewManager.cpp
    src/SmokeTests.h
    src/SmokeTests.cpp
)

target_compile_definitions(AVTailSmokeTests PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=${AVTAIL_MIN_WINDOWS_VERSION}
    WINVER=${AVTAIL_MIN_WINDOWS_VERSION}
)

enable_testing()
add_test(NAME FileWindowSmokeTests COMMAND AVTailSmokeTests)
