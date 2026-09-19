#include "LongPath.h"

#include <windows.h>

namespace avtail {

namespace {

constexpr wchar_t kExtendedPrefix[] = L"\\\\?\\";
constexpr wchar_t kUncPrefix[] = L"\\\\?\\UNC\\";

// GetFullPathNameW resolves relative segments (./..) and returns an absolute
// path - required before prefixing, since \\?\ paths are taken literally and
// never normalized by Windows afterwards (Decisions.md #8).
std::wstring ResolveFullPath(const std::wstring& path) {
    std::wstring buffer(32768, L'\0');  // \\?\ paths max out at ~32,767 chars.
    DWORD writtenLength = GetFullPathNameW(
        path.c_str(), static_cast<DWORD>(buffer.size()), buffer.data(), nullptr);
    if (writtenLength == 0) {
        return path;  // GetFullPathNameW failed; fall back to the input as-is.
    }
    if (writtenLength > buffer.size()) {
        // Buffer was too small (the resolved path exceeds even the 32K
        // limit) - retry once with the exact required size.
        buffer.resize(writtenLength);
        writtenLength = GetFullPathNameW(
            path.c_str(), static_cast<DWORD>(buffer.size()), buffer.data(), nullptr);
        if (writtenLength == 0 || writtenLength > buffer.size()) {
            return path;
        }
    }
    buffer.resize(writtenLength);
    return buffer;
}

}  // namespace

std::wstring ToExtendedLengthPath(const std::wstring& path) {
    if (path.starts_with(kExtendedPrefix)) {
        return path;  // Already prefixed (e.g. read back from config) - don't double-prefix.
    }

    const std::wstring fullPath = ResolveFullPath(path);

    // A resolved UNC path looks like \\server\share\... (exactly two leading
    // backslashes) - needs the \\?\UNC\ form, not a plain \\?\ glued onto
    // the original \\.
    if (fullPath.size() >= 2 && fullPath[0] == L'\\' && fullPath[1] == L'\\') {
        return kUncPrefix + fullPath.substr(2);
    }

    return kExtendedPrefix + fullPath;
}

}  // namespace avtail
