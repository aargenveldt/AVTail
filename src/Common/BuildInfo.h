#pragma once

#include <string>

namespace avtail {

// Versions AVTail is built with (About dialog, section "Build information";
// the same values go into the release notes, cmake/BuildInfo.cmake).
struct BuildInfo {
    std::wstring msvc;           // MSVC toolset (compiler, static CRT/STL), e.g. "19.44.35207"
    std::wstring pcre2;          // e.g. "10.47"
    std::wstring toml;           // toml++, e.g. "3.4.0"
    std::wstring vcpkgBaseline;  // builtin-baseline from vcpkg.json (commit hash)
};

// From the macros of this compilation (_MSC_FULL_VER, PCRE2_MAJOR/MINOR,
// TOML_LIB_*), plus the vcpkg baseline from vcpkg.json.
BuildInfo CompiledBuildInfo();

// Two lines (CRLF) for the About dialog:
// "MSVC 19.44.35207 - PCRE2 10.47 - toml++ 3.4.0" (middle dots) and "vcpkg baseline <hash>".
std::wstring FormatBuildInfo(const BuildInfo& info);

// Markdown list (LF) for the release notes - "AVTailSmokeTests --build-info",
// .github/workflows/release.yml. ASCII only.
std::wstring FormatBuildInfoMarkdown(const BuildInfo& info);

}  // namespace avtail
