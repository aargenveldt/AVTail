#pragma once

#include <string>

namespace avtail {

// Converts an arbitrary file path into Windows' extended-length \\?\ form so
// CreateFileW & co. are not limited by MAX_PATH (260 chars). See
// docs/Decisions.md #8 for why this exists and the pitfalls it guards
// against (UNC paths, double-prefixing, relative paths).
//
// `path` may be relative, absolute, a UNC path, or already \\?\-prefixed.
std::wstring ToExtendedLengthPath(const std::wstring& path);

}  // namespace avtail
