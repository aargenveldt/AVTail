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
    Highlighting.h
    FilterResultStore.h
    FilterResultStore.cpp
    LineFilterEngine.h
    LineFilterEngine.cpp
    FilterLineReader.h
    FilterLineReader.cpp
    Highlighting.cpp
    SmokeTests.h
    SmokeTests.cpp
    FilterSmokeTests.cpp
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
)

target_include_directories(AVTailCommon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

find_package(PCRE2 CONFIG REQUIRED)
# toml++ ([15]): Reader des Konfigurationsformats; nur TomlFormat.cpp bindet
# es ein. vcpkg liefert es kompiliert (TOML_HEADER_ONLY=0, statisch).
find_package(tomlplusplus CONFIG REQUIRED)
# PCRE2::16BIT (not 8BIT - docs/Decisions.md #2): Matcher.cpp matches
# directly on the already UTF-16-decoded line text (TextDecoder's internal
# representation), so a 16-bit-code-unit PCRE2 build is the correct target,
# not the 8-bit/UTF-8 one. PUBLIC because Highlighting.h is included by
# AVTail's own code, which therefore needs the same PCRE2 include path.
# shlwapi: StrCmpLogicalW (natuerliche Sortierung, Glob.cpp).
target_link_libraries(AVTailCommon PUBLIC PCRE2::16BIT shlwapi)
target_link_libraries(AVTailCommon PRIVATE tomlplusplus::tomlplusplus)

target_compile_definitions(AVTailCommon PUBLIC
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=${AVTAIL_MIN_WINDOWS_VERSION}
    WINVER=${AVTAIL_MIN_WINDOWS_VERSION}
)
