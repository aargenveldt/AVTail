#include "LogText.h"

#include <cstdio>

namespace avtail::log {

namespace {

std::wstring SystemMessage(DWORD code, LANGID language) {
    wchar_t* buffer = nullptr;
    const DWORD length =
        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, code, language, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring text = length > 0 ? std::wstring(buffer, length) : std::wstring();
    if (buffer) {
        LocalFree(buffer);
    }
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r' || text.back() == L' ' ||
                             text.back() == L'.')) {
        text.pop_back();
    }
    return text;
}

std::wstring Message(DWORD code) {
    // Englisch, falls auf dem System vorhanden (ERROR_RESOURCE_LANG_NOT_FOUND
    // sonst); dann die Sprache des Systems.
    std::wstring text = SystemMessage(code, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US));
    if (text.empty()) {
        text = SystemMessage(code, 0);
    }
    return text.empty() ? std::wstring(L"unknown error") : text;
}

}  // namespace

std::wstring ErrorText(DWORD error) {
    return Message(error) + L" (" + std::to_wstring(error) + L")";
}

std::wstring HResultText(HRESULT hr) {
    wchar_t code[16];
    std::swprintf(code, std::size(code), L"0x%08lX", static_cast<unsigned long>(hr));
    return Message(static_cast<DWORD>(hr)) + L" (" + code + L")";
}

std::wstring LastErrorText() {
    return ErrorText(GetLastError());
}

std::wstring Narrow(const char* text) {
    if (!text || !*text) {
        return std::wstring();
    }
    for (UINT codePage : {static_cast<UINT>(CP_UTF8), static_cast<UINT>(CP_ACP)}) {
        const DWORD flags = codePage == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0;
        const int length = MultiByteToWideChar(codePage, flags, text, -1, nullptr, 0);
        if (length > 0) {
            std::wstring result(static_cast<std::size_t>(length), L'\0');
            MultiByteToWideChar(codePage, flags, text, -1, result.data(), length);
            result.resize(static_cast<std::size_t>(length) - 1);
            return result;
        }
    }
    return std::wstring();
}

std::wstring Quote(std::wstring_view text) {
    std::wstring result;
    result.reserve(text.size() + 2);
    result += L'"';
    result += text;
    result += L'"';
    return result;
}

std::wstring Bytes(std::uint64_t bytes) {
    std::wstring text = std::to_wstring(bytes) + L" bytes";
    if (bytes < 1024) {
        return text;
    }
    static const wchar_t* const kUnits[] = {L"KB", L"MB", L"GB", L"TB"};
    double value = static_cast<double>(bytes);
    int unit = -1;
    while (value >= 1024.0 && unit < 3) {
        value /= 1024.0;
        ++unit;
    }
    wchar_t formatted[32];
    std::swprintf(formatted, std::size(formatted), L" (%.1f %ls)", value, kUnits[unit]);
    return text + formatted;
}

const wchar_t* OnOff(bool value) {
    return value ? L"on" : L"off";
}

std::wstring Millis(std::chrono::steady_clock::duration duration) {
    return std::to_wstring(std::chrono::duration_cast<std::chrono::milliseconds>(duration).count()) + L" ms";
}

std::wstring TabTag(unsigned id) {
    return L"[tab " + std::to_wstring(id) + L"] ";
}

}  // namespace avtail::log
