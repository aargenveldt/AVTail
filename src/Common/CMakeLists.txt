# Code shared between AVTail and AVTailSmokeTests (both link this in).
# Not needed by TestDataGenerator, which has no dependency on Win32/PCRE2.
add_library(AVTailCommon STATIC
    FileWindow.h
    FileWindow.cpp
    LongPath.h
    LongPath.cpp
    Logging.h
    Logging.cpp
    FileWatchHandler.h
    FileWatchHandler.cpp
    TextDecoder.h
    TextDecoder.cpp
    FileViewManager.h
    FileViewManager.cpp
    ManualWindowPlanner.h
    ManualWindowPlanner.cpp
    SmokeTests.h
    SmokeTests.cpp
)

target_include_directories(AVTailCommon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(AVTailCommon PUBLIC
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=${AVTAIL_MIN_WINDOWS_VERSION}
    WINVER=${AVTAIL_MIN_WINDOWS_VERSION}
)
