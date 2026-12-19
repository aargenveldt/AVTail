# Build information for the About dialog (section "Build information") and
# the release notes: MSVC toolset, PCRE2, toml++ and the vcpkg baseline.
# Included from src/Common/CMakeLists.txt.
#
# The versions come from the macros of the compiled code (src/Common/
# BuildInfo.cpp: _MSC_FULL_VER, PCRE2_MAJOR/MINOR, TOML_LIB_*), not from
# CMake: CMAKE_CXX_COMPILER_VERSION is detected once per build directory and
# stays stale after a Visual Studio update. The release notes take the same
# values from the program itself ("AVTailSmokeTests --build-info",
# .github/workflows/release.yml).
#
# Only the vcpkg baseline needs CMake: "builtin-baseline" from vcpkg.json,
# written into AVTailBuildInfo.h (in AVTAIL_BUILD_INFO_DIR). Changing
# vcpkg.json re-runs the configure step. Only the commit hash - no paths,
# user or host names.

set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${PROJECT_SOURCE_DIR}/vcpkg.json")

file(READ "${PROJECT_SOURCE_DIR}/vcpkg.json" _avtail_manifest)
string(JSON AVTAIL_VCPKG_BASELINE ERROR_VARIABLE _avtail_json_error
       GET "${_avtail_manifest}" builtin-baseline)
if(_avtail_json_error OR NOT AVTAIL_VCPKG_BASELINE MATCHES "^[0-9a-f]+$")
    message(WARNING "vcpkg.json: no valid builtin-baseline (${_avtail_json_error})")
    set(AVTAIL_VCPKG_BASELINE "unknown")
endif()
message(STATUS "vcpkg baseline: ${AVTAIL_VCPKG_BASELINE}")

configure_file("${PROJECT_SOURCE_DIR}/cmake/AVTailBuildInfo.h.in"
               "${AVTAIL_BUILD_INFO_DIR}/AVTailBuildInfo.h" @ONLY)
