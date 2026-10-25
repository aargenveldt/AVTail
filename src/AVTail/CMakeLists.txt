add_executable(AVTail WIN32
    main.cpp
    TextViewBase.h
    TextViewBase.cpp
    TextViewControl.h
    FilterResultView.h
    FilterResultView.cpp
    TextViewControl.cpp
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

# Windows 7's loader rejects an EXE whose PE header declares a newer minimum
# OS version than the machine it runs on. The linker default is already safe
# for a current baseline, so this only needs to be pinned down for the Windows
# 7 target.
if(AVTAIL_MIN_WINDOWS_VERSION STREQUAL "0x0601")
    target_link_options(AVTail PRIVATE "/SUBSYSTEM:WINDOWS,6.01")
endif()

# PCRE2::16BIT comes in transitively via AVTailCommon (PUBLIC link there,
# see src/Common/CMakeLists.txt) - main.cpp's own PCRE2 linkage smoke test
# needs the same target, hence PUBLIC there rather than PRIVATE.
target_link_libraries(AVTail PRIVATE AVTailCommon)
