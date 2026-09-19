# Console-subsystem runner for the FileWindow/LongPath/etc. smoke tests (see
# src/Common/SmokeTests.h) - gives a scriptable exit code instead of requiring
# a debugger to read AVTail.exe's OutputDebugStringW log. Does not need
# PCRE2, so it is not linked here.
add_executable(AVTailSmokeTests
    SmokeTestMain.cpp
)

target_link_libraries(AVTailSmokeTests PRIVATE AVTailCommon)
