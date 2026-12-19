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
    Matcher.h
    Matcher.cpp
    BytePrefilter.h
    BytePrefilter.cpp
    Highlighting.h
    FilterResultStore.h
    FilterResultStore.cpp
    FilterProgram.h
    FilterProgram.cpp
    ScopedGroup.h
    ScopedGroup.cpp
    ScopedGroupSmokeTests.cpp
    LineFilterEngine.h
    LineFilterEngine.cpp
    FilterLineReader.h
    FilterLineReader.cpp
    FilterGroupColumns.h
    FilterGroupColumns.cpp
    Highlighting.cpp
    SmokeTests.h
    SmokeTests.cpp
    FilterSmokeTests.cpp
    FilterEqualitySmokeTests.cpp
    DisplayText.h
    DisplayText.cpp
    RecentFileList.h
    RecentFileList.cpp
    ActivityMeter.h
    ActivityMeter.cpp
    EncodingChoice.h
    EncodingChoice.cpp
    TabStripModel.h
    TabStripModel.cpp
    TextWrap.h
    TextWrap.cpp
    SpecialChars.h
    SpecialChars.cpp
    SpecialCharsSmokeTests.cpp
    LineSelection.h
    LineSelection.cpp
    FileLineScanner.h
    FileLineScanner.cpp
    ClipboardHtml.h
    ClipboardHtml.cpp
    LineCaret.h
    LineCaret.cpp
    FilterInputModel.h
    FilterInputModel.cpp
    EditableList.h
    FavoriteList.h
    FavoriteList.cpp
    HighlightRuleList.h
    HighlightRuleList.cpp
    ConfigSet.h
    ConfigSet.cpp
    ConfigSetReferences.h
    ConfigSetReferences.cpp
    GuiSmokeTests.cpp
    LogOptions.h
    LogOptions.cpp
    CommandLine.h
    CommandLine.cpp
    LogConfig.h
    LogConfig.cpp
    LogText.h
    LogText.cpp
    Glob.h
    Glob.cpp
    GlobSmokeTests.cpp
    FileCollector.h
    FileCollector.cpp
    PathMacros.h
    PathMacros.cpp
    PathMacrosSmokeTests.cpp
    FastOpen.h
    FastOpen.cpp
    FastOpenSmokeTests.cpp
    SettingsModel.h
    SettingsModel.cpp
    SettingsSmokeTests.cpp
    CommandLineSmokeTests.cpp
    ConfigTree.h
    ConfigTree.cpp
    TomlFormat.h
    TomlFormat.cpp
    ConfigTreeSmokeTests.cpp
    ConfigExchange.h
    ConfigExchange.cpp
    ConfigExchangeSmokeTests.cpp
    ConfigMerge.h
    ConfigMerge.cpp
    ConfigMergeSmokeTests.cpp
    FilterCellFormat.h
    FilterCellFormat.cpp
    FilterExport.h
    FilterExport.cpp
    FilterSpool.h
    FilterSpool.cpp
    FilterExportSmokeTests.cpp
    FilterSpoolSmokeTests.cpp
    FindText.h
    FindText.cpp
    FindTextSmokeTests.cpp
    HelpDocument.h
    HelpDocument.cpp
    HelpDocumentSmokeTests.cpp
    BuildInfo.h
    BuildInfo.cpp
    BuildInfoSmokeTests.cpp
    Win7CompatSmokeTests.cpp
)

target_include_directories(AVTailCommon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

find_package(PCRE2 CONFIG REQUIRED)
# toml++ ([15]): Reader des Konfigurationsformats; nur TomlFormat.cpp bindet
# es ein, header-only ohne Formatierer (Defines dort). vcpkg liefert es
# kompiliert mit allen Formatierern (TOML_HEADER_ONLY=0 am Target) - die
# zogen u.a. die Ryu-Tabellen von std::to_chars mit (ca. 120 KB,
# docs/ToDo.md "Programmgroesse - Nachtrag [15]"). Deshalb nur der
# Include-Pfad, nicht das Target.
find_package(tomlplusplus CONFIG REQUIRED)
get_target_property(AVTAIL_TOML_INCLUDE tomlplusplus::tomlplusplus INTERFACE_INCLUDE_DIRECTORIES)
# PCRE2::16BIT (not 8BIT - docs/Decisions.md #2): Matcher.cpp matches
# directly on the already UTF-16-decoded line text (TextDecoder's internal
# representation), so a 16-bit-code-unit PCRE2 build is the correct target,
# not the 8-bit/UTF-8 one. PUBLIC because Highlighting.h is included by
# AVTail's own code, which therefore needs the same PCRE2 include path.
# shlwapi: StrCmpLogicalW (natuerliche Sortierung, Glob.cpp).
target_link_libraries(AVTailCommon PUBLIC PCRE2::16BIT shlwapi)
target_include_directories(AVTailCommon PRIVATE ${AVTAIL_TOML_INCLUDE})

# Build information (About dialog, release notes): versions of the toolset
# and the libraries, vcpkg baseline - see cmake/BuildInfo.cmake.
set(AVTAIL_BUILD_INFO_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
include("${PROJECT_SOURCE_DIR}/cmake/BuildInfo.cmake")
target_include_directories(AVTailCommon PRIVATE "${AVTAIL_BUILD_INFO_DIR}")

target_compile_definitions(AVTailCommon PUBLIC
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=${AVTAIL_MIN_WINDOWS_VERSION}
    WINVER=${AVTAIL_MIN_WINDOWS_VERSION}
)

# Windows 7 build (x86, AVTAIL_MIN_WINDOWS_VERSION 0x0601): replacements for
# Windows 8+ APIs the static STL imports directly - see Win7Compat.cpp. An
# OBJECT library, not part of AVTailCommon.lib: the replacement import slots
# must come from object files, which always win over kernel32.lib, while
# from a static library the linker might take kernel32.lib's instead.
# /safeseh: x86 objects without it make the linker refuse /SAFESEH.
if(AVTAIL_WIN7_COMPAT)
    add_library(AVTailWin7Compat OBJECT
        Win7Compat.cpp
        Win7CompatImports_x86.asm
    )
    target_compile_definitions(AVTailWin7Compat PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WIN32_WINNT=${AVTAIL_MIN_WINDOWS_VERSION}
        WINVER=${AVTAIL_MIN_WINDOWS_VERSION}
    )
    target_compile_options(AVTailWin7Compat PRIVATE "$<$<COMPILE_LANGUAGE:ASM_MASM>:/nologo;/safeseh>")
endif()
