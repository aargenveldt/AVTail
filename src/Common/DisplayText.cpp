#include "DisplayText.h"

#include <cwchar>

namespace avtail {

std::wstring FormatFileSize(std::int64_t bytes) {
    if (bytes < 1024) {
        return std::to_wstring(bytes < 0 ? 0 : bytes) + L" B";
    }
    static const wchar_t* const kUnits[] = {L"KiB", L"MiB", L"GiB"};
    constexpr int kUnitCount = sizeof(kUnits) / sizeof(kUnits[0]);
    double value = static_cast<double>(bytes) / 1024.0;
    int unit = 0;
    // Weiterschalten, solange der auf eine Nachkommastelle GERUNDETE Wert
    // die Einheit sprengen wuerde - sonst entstuende "1024.0 KiB".
    while (unit + 1 < kUnitCount && value >= 1023.95) {
        value /= 1024.0;
        ++unit;
    }
    wchar_t buffer[64];
    swprintf_s(buffer, L"%.1f %ls", value, kUnits[unit]);
    return buffer;
}

std::wstring FileNameOf(const std::wstring& path) {
    const std::size_t separator = path.find_last_of(L"\\/");
    return separator == std::wstring::npos ? path : path.substr(separator + 1);
}

}  // namespace avtail
