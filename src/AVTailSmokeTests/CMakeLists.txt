# Console-subsystem runner for the FileWindow/LongPath/etc. smoke tests (see
# src/Common/SmokeTests.h) - gives a scriptable exit code instead of requiring
# a debugger or a GUI. Does not need
# PCRE2, so it is not linked here.
add_executable(AVTailSmokeTests
    SmokeTestMain.cpp
    HelpContentSmokeTests.cpp
)

target_link_libraries(AVTailSmokeTests PRIVATE AVTailCommon)
# Windows 7 build: same replacements as AVTail (src/Common/Win7Compat.cpp),
# so Win7CompatSmokeTests.cpp runs through them.
if(AVTAIL_WIN7_COMPAT)
    target_link_libraries(AVTailSmokeTests PRIVATE AVTailWin7Compat)
endif()

# [23] HelpContentSmokeTests: liest docs/help/en aus dem Quellbaum und prueft
# die Zuordnung der Kontexthilfe (src/AVTail/HelpContextTable.h, resource.h).
target_include_directories(AVTailSmokeTests PRIVATE
    "${PROJECT_SOURCE_DIR}/src/AVTail"
    "${PROJECT_SOURCE_DIR}/src/AVTail/resources"
)
target_compile_definitions(AVTailSmokeTests PRIVATE "AVTAIL_SOURCE_DIR=\"${PROJECT_SOURCE_DIR}\"")
