add_executable(AVTail WIN32
    main.cpp
    FileTab.h
    FileTab.cpp
    GotoLineDialog.h
    GotoLineDialog.cpp
    FindDialog.h
    FindDialog.cpp
    FindActivity.h
    FindActivity.cpp
    MainWindow.h
    MainWindow.cpp
    Strings.h
    Strings.cpp
    OpenFileDialog.h
    OpenFileDialog.cpp
    RecentFilesRegistry.h
    RecentFilesRegistry.cpp
    AboutDialog.h
    AboutDialog.cpp
    ShellActions.h
    ShellActions.cpp
    MainToolbar.h
    MainToolbar.cpp
    TabStrip.h
    TabStrip.cpp
    TabView.h
    TabView.cpp
    IndicatorDrawing.h
    IndicatorDrawing.cpp
    GlyphDrawing.h
    GlyphDrawing.cpp
    ColorChooser.h
    ColorChooser.cpp
    FilterPanel.h
    FilterPanel.cpp
    FilterDropDown.h
    SearchInput.h
    FontList.h
    FontOptionsDialog.h
    FontOptionsDialog.cpp
    CheckListView.h
    CheckListView.cpp
    HighlightRuleListView.h
    HighlightRuleListView.cpp
    FavoritesListView.h
    FavoritesListView.cpp
    FavoritesEditor.h
    FavoritesEditor.cpp
    FavoritesDialog.h
    FavoritesDialog.cpp
    HighlightRulesEditor.h
    HighlightRulesEditor.cpp
    HighlightRulesDialog.h
    HighlightRulesDialog.cpp
    FontList.cpp
    SearchInput.cpp
    FilterDropDown.cpp
    FilterLibrary.h
    FilterLibraryRegistry.h
    FilterLibraryRegistry.cpp
    RegistryValues.h
    RegistryValues.cpp
    HighlightRulesRegistry.h
    HighlightRulesRegistry.cpp
    ConfigSetRegistry.h
    ConfigSetRegistry.cpp
    ConfigStore.h
    ConfigStore.cpp
    ConfigFile.h
    ConfigFile.cpp
    ConfigFileWatcher.h
    ConfigFileWatcher.cpp
    FastOpenRegistry.h
    FastOpenRegistry.cpp
    FastOpenDialog.h
    FastOpenDialog.cpp
    ConfigSetGeneralEditor.h
    ConfigSetGeneralEditor.cpp
    DisplayDefaultsEditor.h
    DisplayDefaultsEditor.cpp
    ConfigSetsDialog.h
    ConfigSetsDialog.cpp
    ChoiceDialog.cpp
    ReferencePopup.cpp
    ReferenceEditing.cpp
    AddReferencesDialog.cpp
    Startup.h
    Toast.h
    Toast.cpp
    SearchProgress.h
    SearchProgress.cpp
    FilterExportDialog.h
    FilterExportDialog.cpp
    ConfigTransfer.h
    ConfigTransfer.cpp
    ConfigExchangeDialog.h
    ConfigExchangeDialog.cpp
    AppSettings.h
    AppSettings.cpp
    SettingsCatalog.h
    SettingsCatalog.cpp
    FollowBanner.h
    FollowBanner.cpp
    OptionsDialog.cpp
    ToolbarLayoutEditor.cpp
    Startup.cpp
    CrashHandler.h
    CrashHandler.cpp
    TextViewBase.h
    TextViewBase.cpp
    TextViewControl.h
    FilterResultView.h
    FilterResultView.cpp
    FilterResultColumns.cpp
    GutterSymbols.cpp
    GroupElementListView.cpp
    FilterGroupDialog.cpp
    FilterColumnHeader.h
    FilterColumnHeader.cpp
    TextViewControl.cpp
    ContextHelp.h
    ContextHelp.cpp
    HelpContextTable.h
    HelpPictures.h
    HelpPictures.cpp
    HelpContent.h
    HelpContent.cpp
    HelpTextView.h
    HelpTextView.cpp
    HelpActions.h
    HelpActions.cpp
    HelpWindow.h
    HelpWindow.cpp
    resources/AVTail.rc
    resources/resource.h
)

# AVTailVersion.h is generated from the project() version (root
# CMakeLists.txt) plus the git state (commit count, short hash, "+" for
# uncommitted changes) - shared by the C++ code and AVTail.rc's VERSIONINFO.
# The script runs on every build so the hash is never stale; it only rewrites
# the header when the content changes (no needless rebuilds).
set(AVTAIL_VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated/AVTailVersion.h")
add_custom_target(AVTailVersionHeader
    COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}"
        "-DTEMPLATE=${CMAKE_CURRENT_SOURCE_DIR}/resources/AVTailVersion.h.in"
        "-DOUTPUT=${AVTAIL_VERSION_HEADER}"
        "-DVERSION_MAJOR=${PROJECT_VERSION_MAJOR}"
        "-DVERSION_MINOR=${PROJECT_VERSION_MINOR}"
        "-DVERSION_PATCH=${PROJECT_VERSION_PATCH}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/resources/GenerateVersion.cmake"
    BYPRODUCTS "${AVTAIL_VERSION_HEADER}"
    COMMENT "Updating AVTailVersion.h from git"
    VERBATIM
)
add_dependencies(AVTail AVTailVersionHeader)

# THIRD-PARTY-NOTICES.txt: licences of the bundled third-party components,
# embedded via AVTail.rc (RCDATA) and shipped next to the EXE.
set(AVTAIL_NOTICES "${CMAKE_CURRENT_BINARY_DIR}/generated/THIRD-PARTY-NOTICES.txt")
set(AVTAIL_NOTICE_SOURCES
    "${PROJECT_SOURCE_DIR}/cmake/GenerateThirdPartyNotices.cmake"
    "${PROJECT_SOURCE_DIR}/third_party/licenses/PCRE2-LICENCE.md"
    "${PROJECT_SOURCE_DIR}/third_party/licenses/sljit-LICENSE.txt"
    "${PROJECT_SOURCE_DIR}/third_party/licenses/tomlplusplus-LICENSE.txt"
    "${PROJECT_SOURCE_DIR}/third_party/fugue-icons/LICENSE-ICONS.md"
)
add_custom_command(
    OUTPUT "${AVTAIL_NOTICES}"
    COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}"
        "-DOUTPUT=${AVTAIL_NOTICES}"
        "-DPCRE2_VERSION=${pcre2_VERSION}"
        -P "${PROJECT_SOURCE_DIR}/cmake/GenerateThirdPartyNotices.cmake"
    DEPENDS ${AVTAIL_NOTICE_SOURCES}
    COMMENT "Generating THIRD-PARTY-NOTICES.txt"
    VERBATIM
)
add_custom_target(AVTailThirdPartyNotices DEPENDS "${AVTAIL_NOTICES}")

# AVTail's own licence (LICENSE, MIT) - embedded via AVTail.rc (RCDATA) and shown
# before the third-party notices (Help -> Licenses). configure_file re-runs the
# configure step when LICENSE changes.
set(AVTAIL_LICENSE_COPY "${CMAKE_CURRENT_BINARY_DIR}/generated/LICENSE.txt")
configure_file("${PROJECT_SOURCE_DIR}/LICENSE" "${AVTAIL_LICENSE_COPY}" COPYONLY)
add_dependencies(AVTail AVTailThirdPartyNotices)
# [23] Help content: docs/help/en/*.md (+ cheatsheets/) joined into one
# UTF-8 file, embedded via AVTail.rc (RCDATA IDR_HELP_CONTENT).
set(AVTAIL_HELP_DIR "${PROJECT_SOURCE_DIR}/docs/help/en")
set(AVTAIL_HELP_CONTENT "${CMAKE_CURRENT_BINARY_DIR}/generated/help-en.md")
file(GLOB_RECURSE AVTAIL_HELP_SOURCES CONFIGURE_DEPENDS "${AVTAIL_HELP_DIR}/*.md")
add_custom_command(
    OUTPUT "${AVTAIL_HELP_CONTENT}"
    COMMAND "${CMAKE_COMMAND}"
        "-DHELP_DIR=${AVTAIL_HELP_DIR}"
        "-DOUTPUT=${AVTAIL_HELP_CONTENT}"
        -P "${PROJECT_SOURCE_DIR}/cmake/GenerateHelpContent.cmake"
    DEPENDS ${AVTAIL_HELP_SOURCES} "${PROJECT_SOURCE_DIR}/cmake/GenerateHelpContent.cmake"
    COMMENT "Generating help-en.md"
    VERBATIM
)
add_custom_target(AVTailHelpContent DEPENDS "${AVTAIL_HELP_CONTENT}")
add_dependencies(AVTail AVTailHelpContent)
target_include_directories(AVTail PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources"
)

# rc.exe doesn't report the files an .rc includes (RT_MANIFEST etc.) the way
# cl.exe reports #includes, so Ninja/Make can't discover on its own that
# AVTail.rc depends on app.manifest, the icon and the headers - without this,
# editing only one of them silently leaves a stale embedded copy until
# something else forces a from-scratch rebuild.
file(GLOB AVTAIL_TOOLBAR_ICONS "${CMAKE_CURRENT_SOURCE_DIR}/resources/toolbar/*.ico")
set_source_files_properties(resources/AVTail.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/app.manifest;${CMAKE_CURRENT_SOURCE_DIR}/resources/AVTail.ico;${CMAKE_CURRENT_SOURCE_DIR}/resources/resource.h;${CMAKE_CURRENT_BINARY_DIR}/generated/AVTailVersion.h;${AVTAIL_NOTICES};${AVTAIL_LICENSE_COPY};${AVTAIL_HELP_CONTENT};${AVTAIL_TOOLBAR_ICONS}"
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
# see src/Common/CMakeLists.txt). The library versions for the About dialog
# come from src/Common/BuildInfo.cpp.
# msimg32: AlphaBlend (halbtransparenter Anfasser der Filteransicht).
target_link_libraries(AVTail PRIVATE AVTailCommon comctl32 msimg32 ole32 shell32 uxtheme)
# Windows 7 build: replacements for Windows 8+ imports of the static STL
# (src/Common/Win7Compat.cpp).
if(AVTAIL_WIN7_COMPAT)
    target_link_libraries(AVTail PRIVATE AVTailWin7Compat)
endif()
