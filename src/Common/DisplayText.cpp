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

std::wstring FolderOf(const std::wstring& path) {
    const std::size_t separator = path.find_last_of(L"\\/");
    if (separator == std::wstring::npos) {
        return std::wstring();
    }
    // "C:\x" -> "C:\" (ohne Trenner waere "C:" das aktuelle Verzeichnis auf C:).
    if (separator == 2 && path[1] == L':') {
        return path.substr(0, 3);
    }
    return path.substr(0, separator);
}

namespace {

constexpr wchar_t kEllipsis[] = L"...";
constexpr std::size_t kEllipsisLength = 3;
// [12]: "10 Zeichen vor der Extension" (Tabs und Recent-Liste) bzw. "die
// ersten 10 Zeichen des Dateinamens" (Recent-Liste).
constexpr std::size_t kKeepChars = 10;

// Extension inkl. Punkt; leer, wenn es keine gibt. Ein fuehrender Punkt
// (".gitignore") ist keine Extension.
std::wstring ExtensionOf(const std::wstring& name) {
    const std::size_t dot = name.find_last_of(L'.');
    return dot == std::wstring::npos || dot == 0 ? std::wstring() : name.substr(dot);
}

// "erste 10 Zeichen...10 Zeichen vor der Extension.ext" - unveraendert,
// wenn der Name dadurch nicht kuerzer wuerde.
std::wstring ShortenFileNameMiddle(const std::wstring& name) {
    const std::wstring extension = ExtensionOf(name);
    const std::size_t stemLength = name.size() - extension.size();
    if (stemLength <= 2 * kKeepChars + kEllipsisLength) {
        return name;
    }
    return name.substr(0, kKeepChars) + kEllipsis + name.substr(stemLength - kKeepChars, kKeepChars) + extension;
}

}  // namespace

std::wstring AbbreviateFileName(const std::wstring& name, int maxChars) {
    const std::size_t limit = static_cast<std::size_t>(maxChars < 20 ? 20 : maxChars);
    if (name.size() <= limit) {
        return name;
    }
    const std::wstring extension = ExtensionOf(name);
    const std::size_t stemLength = name.size() - extension.size();
    const std::size_t tailLength = (stemLength < kKeepChars ? stemLength : kKeepChars) + extension.size();
    if (tailLength + kEllipsisLength >= limit) {
        // Riesige Extension - kein sinnvoller Kopf mehr moeglich.
        return name.substr(0, limit - kEllipsisLength) + kEllipsis;
    }
    const std::size_t headLength = limit - kEllipsisLength - tailLength;
    return name.substr(0, headLength) + kEllipsis + name.substr(name.size() - tailLength);
}

std::wstring AbbreviatePath(const std::wstring& path, int maxChars) {
    const std::size_t limit = static_cast<std::size_t>(maxChars < 0 ? 0 : maxChars);
    if (path.size() <= limit) {
        return path;
    }

    // Anfang: "C:\" bzw. die ersten fuenf Zeichen (UNC "\\Hos...").
    const bool hasDrive = path.size() >= 3 && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/');
    const std::size_t headLength = hasDrive ? 3 : (path.size() < 5 ? path.size() : 5);
    const std::wstring head = path.substr(0, headLength);

    const std::size_t separator = path.find_last_of(L"\\/");
    if (separator == std::wstring::npos || separator < headLength) {
        // Kein Verzeichnisanteil hinter dem Anfang - nur der Name ist kuerzbar.
        return head + ShortenFileNameMiddle(path.substr(headLength));
    }
    std::wstring name = path.substr(separator + 1);
    // Verzeichnisanteil zwischen Anfang und Name, inkl. des Trenners vor dem
    // Namen: "\a\b\".
    const std::wstring middle = path.substr(headLength, separator + 1 - headLength);

    if (head.size() + kEllipsisLength + 1 + name.size() > limit) {
        name = ShortenFileNameMiddle(name);
    }
    // Von hinten so viele ganze Verzeichnisse des Mittelteils behalten, wie
    // passen; mindestens der Trenner vor dem Namen.
    const std::size_t budget = limit > head.size() + kEllipsisLength + name.size()
                                   ? limit - head.size() - kEllipsisLength - name.size()
                                   : 0;
    std::size_t keepFrom = middle.size() - 1;  // nur der letzte Trenner.
    for (std::size_t i = middle.size() - 1; i-- > 0;) {
        if ((middle[i] == L'\\' || middle[i] == L'/') && middle.size() - i <= budget) {
            keepFrom = i;
        }
    }
    return head + kEllipsis + middle.substr(keepFrom) + name;
}

}  // namespace avtail
