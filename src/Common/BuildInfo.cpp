#include "BuildInfo.h"

#define PCRE2_CODE_UNIT_WIDTH 16
#include <pcre2.h>

#include <cwchar>

#include "AVTailBuildInfo.h"
#include "TomlFormat.h"

namespace avtail {

namespace {

std::wstring MsvcVersion() {
#if defined(_MSC_FULL_VER)
    // _MSC_FULL_VER: e.g. 194435207 -> "19.44.35207".
    const long full = _MSC_FULL_VER;
    wchar_t buffer[32];
    swprintf_s(buffer, L"%ld.%02ld.%ld", full / 10000000, (full / 100000) % 100, full % 100000);
    return buffer;
#else
    return L"unknown";
#endif
}

}  // namespace

BuildInfo CompiledBuildInfo() {
    BuildInfo info;
    info.msvc = MsvcVersion();
    info.pcre2 = std::to_wstring(PCRE2_MAJOR) + L"." + std::to_wstring(PCRE2_MINOR);
    info.toml = cfg::TomlLibraryVersion();
    info.vcpkgBaseline = AVTAIL_VCPKG_BASELINE;
    return info;
}

std::wstring FormatBuildInfo(const BuildInfo& info) {
    // \u00B7: middle dot as separator.
    return L"MSVC " + info.msvc + L"  \u00B7  PCRE2 " + info.pcre2 + L"  \u00B7  toml++ " + info.toml +
           L"\r\nvcpkg baseline " + info.vcpkgBaseline;
}

std::wstring FormatBuildInfoMarkdown(const BuildInfo& info) {
    return L"- MSVC toolset (compiler, static CRT/STL): " + info.msvc + L"\n- PCRE2: " + info.pcre2 +
           L"\n- toml++: " + info.toml + L"\n- vcpkg baseline: `" + info.vcpkgBaseline + L"`\n";
}

}  // namespace avtail
