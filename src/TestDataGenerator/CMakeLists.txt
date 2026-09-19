# Standalone console tool: no dependency on AVTailCommon or PCRE2, and (unlike
# AVTail) not held to the Windows 7 baseline (see AVTAIL_MIN_WINDOWS_VERSION
# in the root CMakeLists.txt) - it is a developer/test utility, not part of
# the shipped product.
add_executable(TestDataGenerator
    Options.h
    Encoding.h
    Encoding.cpp
    TimeFormat.h
    TimeFormat.cpp
    WordPool.h
    WordPool.cpp
    Pattern.h
    Pattern.cpp
    ParamDispatch.h
    ParamDispatch.cpp
    FileEncoding.h
    FileEncoding.cpp
    CommandFile.h
    CommandFile.cpp
    CommandLine.h
    CommandLine.cpp
    Console.h
    Console.cpp
    main.cpp
)

target_compile_definitions(TestDataGenerator PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)
