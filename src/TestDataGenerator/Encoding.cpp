#include "Encoding.h"

#include <windows.h>

namespace tdg {

std::string WideToAnsi(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(1252, 0, text.c_str(), static_cast<int>(text.size()),
                                            nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string result(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(1252, 0, text.c_str(), static_cast<int>(text.size()), result.data(), needed,
                         nullptr, nullptr);
    return result;
}

std::wstring AnsiToWide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(1252, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring result(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(1252, 0, text.c_str(), static_cast<int>(text.size()), result.data(), needed);
    return result;
}

} // namespace tdg
