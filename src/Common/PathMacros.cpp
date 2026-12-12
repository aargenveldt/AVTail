#include "PathMacros.h"

#include <windows.h>

#include <cwchar>
#include <cwctype>

#include "Glob.h"

namespace avtail::macros {

namespace {

constexpr long long kTicksPerSecond = 10'000'000;
constexpr long long kTicksPerDay = 86'400 * kTicksPerSecond;

const wchar_t* const kMonthNames[] = {L"January", L"February", L"March",     L"April",   L"May",      L"June",
                                      L"July",    L"August",   L"September", L"October", L"November", L"December"};
const wchar_t* const kDayNames[] = {L"Sunday",   L"Monday", L"Tuesday", L"Wednesday",
                                    L"Thursday", L"Friday", L"Saturday"};

enum class Macro { Date, Timestamp, TimestampUtc };

long long ToTicks(const FILETIME& time) {
    return static_cast<long long>((static_cast<unsigned long long>(time.dwHighDateTime) << 32) | time.dwLowDateTime);
}

FILETIME FromTicks(long long ticks) {
    FILETIME time{};
    time.dwLowDateTime = static_cast<DWORD>(static_cast<unsigned long long>(ticks) & 0xFFFFFFFFu);
    time.dwHighDateTime = static_cast<DWORD>(static_cast<unsigned long long>(ticks) >> 32);
    return time;
}

// Ein Zeitpunkt zum Formatieren: Kalenderfelder plus 100-ns-Bruchteil der
// Sekunde und Abstand zu UTC in Minuten.
struct Moment {
    SYSTEMTIME fields{};
    long long fractionTicks = 0;
    int utcOffsetMinutes = 0;
    bool utc = false;
};

bool MomentFromTicks(long long ticks, Moment& moment) {
    if (ticks < 0) {
        return false;
    }
    const FILETIME time = FromTicks(ticks);
    if (!FileTimeToSystemTime(&time, &moment.fields)) {
        return false;
    }
    moment.fractionTicks = ticks % kTicksPerSecond;
    return true;
}

// UTC-Zeitpunkt -> lokale Zeit (mit der Sommerzeitregel jenes Tages).
bool LocalMoment(long long utcTicks, Moment& moment) {
    Moment utc;
    if (!MomentFromTicks(utcTicks, utc)) {
        return false;
    }
    SYSTEMTIME local{};
    if (!SystemTimeToTzSpecificLocalTime(nullptr, &utc.fields, &local)) {
        return false;
    }
    FILETIME localFile{};
    if (!SystemTimeToFileTime(&local, &localFile)) {
        return false;
    }
    // SystemTimeToTzSpecificLocalTime rundet auf Millisekunden - den
    // genauen Bruchteil vom UTC-Zeitpunkt nehmen.
    const long long localTicks = (ToTicks(localFile) / kTicksPerSecond) * kTicksPerSecond + utc.fractionTicks;
    if (!MomentFromTicks(localTicks, moment)) {
        return false;
    }
    moment.utcOffsetMinutes = static_cast<int>((localTicks - utcTicks) / (60 * kTicksPerSecond));
    return true;
}

std::wstring Pad(int value, int digits) {
    std::wstring text = std::to_wstring(value < 0 ? -value : value);
    while (static_cast<int>(text.size()) < digits) {
        text.insert(text.begin(), L'0');
    }
    return value < 0 ? L"-" + text : text;
}

std::wstring DateSeparator() {
    wchar_t separator[8]{};
    if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SDATE, separator, 8) > 0) {
        return separator;
    }
    return L".";
}

std::wstring Upper(std::wstring text) {
    if (!text.empty()) {
        CharUpperBuffW(text.data(), static_cast<DWORD>(text.size()));
    }
    return text;
}

// Laenge der Folge gleicher Zeichen ab `i`.
std::size_t RunLength(const std::wstring& format, std::size_t i) {
    std::size_t end = i;
    while (end < format.size() && format[end] == format[i]) {
        ++end;
    }
    return end - i;
}

// DATE-Format. `base` = Position des Formats im ganzen Text.
bool FormatDate(const std::wstring& format, std::size_t base, const SYSTEMTIME& date, std::wstring& out,
                std::optional<Problem>& problem) {
    auto fail = [&](std::size_t at) {
        problem = Problem{Problem::Kind::InvalidFormat, base + at, std::wstring()};
        return false;
    };
    for (std::size_t i = 0; i < format.size();) {
        const wchar_t ch = format[i];
        if (ch == L'\\') {
            if (i + 1 >= format.size()) {
                return fail(i);
            }
            out += format[i + 1];
            i += 2;
            continue;
        }
        if (ch == L'.') {
            out += DateSeparator();
            ++i;
            continue;
        }
        const std::size_t count = RunLength(format, i);
        if (ch == L'd') {
            if (count > 2) {
                return fail(i);
            }
            out += Pad(date.wDay, static_cast<int>(count));
        } else if (ch == L'M') {
            if (count > 4) {
                return fail(i);
            }
            if (count <= 2) {
                out += Pad(date.wMonth, static_cast<int>(count));
            } else if (count == 3) {
                out += Upper(std::wstring(kMonthNames[date.wMonth - 1]).substr(0, 3));
            } else {
                out += kMonthNames[date.wMonth - 1];
            }
        } else if (ch == L'y') {
            if (count == 2) {
                out += Pad(date.wYear % 100, 2);
            } else if (count == 4) {
                out += Pad(date.wYear, 4);
            } else {
                return fail(i);
            }
        } else {
            out += ch;
            i += 1;
            continue;
        }
        i += count;
    }
    return true;
}

// Teilmenge der benutzerdefinierten .NET-Formate (Invariant Culture).
bool FormatTimestamp(const std::wstring& format, std::size_t base, const Moment& moment, std::wstring& out,
                     std::optional<Problem>& problem) {
    auto fail = [&](std::size_t at) {
        problem = Problem{Problem::Kind::InvalidFormat, base + at, std::wstring()};
        return false;
    };
    const SYSTEMTIME& t = moment.fields;
    for (std::size_t i = 0; i < format.size();) {
        wchar_t ch = format[i];
        if (ch == L'\\') {
            if (i + 1 >= format.size()) {
                return fail(i);
            }
            out += format[i + 1];
            i += 2;
            continue;
        }
        if (ch == L'\'' || ch == L'"') {
            const std::size_t close = format.find(ch, i + 1);
            if (close == std::wstring::npos) {
                return fail(i);
            }
            out += format.substr(i + 1, close - i - 1);
            i = close + 1;
            continue;
        }
        bool single = false;
        if (ch == L'%') {
            // "%d": genau ein Bezeichner.
            if (i + 1 >= format.size()) {
                return fail(i);
            }
            ++i;
            ch = format[i];
            single = true;
        }
        const std::size_t count = single ? 1 : RunLength(format, i);
        const int n = static_cast<int>(count);
        switch (ch) {
            case L'd':
                if (n <= 2) {
                    out += Pad(t.wDay, n);
                } else if (n == 3) {
                    out += std::wstring(kDayNames[t.wDayOfWeek]).substr(0, 3);
                } else {
                    out += kDayNames[t.wDayOfWeek];
                }
                break;
            case L'f':
            case L'F': {
                if (n > 7) {
                    return fail(i);
                }
                std::wstring digits = Pad(static_cast<int>(moment.fractionTicks), 7).substr(0, count);
                if (ch == L'F') {
                    while (!digits.empty() && digits.back() == L'0') {
                        digits.pop_back();
                    }
                }
                out += digits;
                break;
            }
            case L'h':
                out += Pad(t.wHour % 12 == 0 ? 12 : t.wHour % 12, n >= 2 ? 2 : 1);
                break;
            case L'H':
                out += Pad(t.wHour, n >= 2 ? 2 : 1);
                break;
            case L'm':
                out += Pad(t.wMinute, n >= 2 ? 2 : 1);
                break;
            case L's':
                out += Pad(t.wSecond, n >= 2 ? 2 : 1);
                break;
            case L'M':
                if (n <= 2) {
                    out += Pad(t.wMonth, n);
                } else if (n == 3) {
                    out += std::wstring(kMonthNames[t.wMonth - 1]).substr(0, 3);
                } else {
                    out += kMonthNames[t.wMonth - 1];
                }
                break;
            case L't':
                out += n == 1 ? std::wstring(t.wHour < 12 ? L"A" : L"P") : std::wstring(t.wHour < 12 ? L"AM" : L"PM");
                break;
            case L'y':
                if (n == 1) {
                    out += std::to_wstring(t.wYear % 100);
                } else if (n == 2) {
                    out += Pad(t.wYear % 100, 2);
                } else {
                    out += Pad(t.wYear, n);
                }
                break;
            case L'z': {
                const int minutes = moment.utcOffsetMinutes;
                const std::wstring sign = minutes < 0 ? L"-" : L"+";
                const int absolute = minutes < 0 ? -minutes : minutes;
                if (n == 1) {
                    out += sign + std::to_wstring(absolute / 60);
                } else if (n == 2) {
                    out += sign + Pad(absolute / 60, 2);
                } else {
                    out += sign + Pad(absolute / 60, 2) + L":" + Pad(absolute % 60, 2);
                }
                break;
            }
            case L'K':
                if (moment.utc) {
                    out += L"Z";
                } else {
                    const int minutes = moment.utcOffsetMinutes;
                    const int absolute = minutes < 0 ? -minutes : minutes;
                    out += (minutes < 0 ? L"-" : L"+") + Pad(absolute / 60, 2) + L":" + Pad(absolute % 60, 2);
                }
                break;
            default:
                out.append(count, ch);
                break;
        }
        i += count;
    }
    return true;
}

// Param von DATE: [+|-]Ziffern. Liefert das Ende; npos = ungueltig.
std::size_t ParseDays(const std::wstring& text, std::size_t start, long long& days) {
    std::size_t i = start;
    bool negative = false;
    if (i < text.size() && (text[i] == L'+' || text[i] == L'-')) {
        negative = text[i] == L'-';
        ++i;
    }
    const std::size_t digitsStart = i;
    long long value = 0;
    while (i < text.size() && std::iswdigit(text[i])) {
        if (value < 1'000'000) {
            value = value * 10 + (text[i] - L'0');
        }
        ++i;
    }
    if (i == digitsStart) {
        return i == start ? start : std::wstring::npos;  // leer ist erlaubt, ein Vorzeichen allein nicht.
    }
    if (value > 100'000) {
        return std::wstring::npos;
    }
    days = negative ? -value : value;
    return i;
}

// Ziffern ab `i` (hoechstens `maxDigits`); false = keine.
bool ReadNumber(const std::wstring& text, std::size_t& i, long long& value, std::size_t maxDigits) {
    const std::size_t start = i;
    value = 0;
    while (i < text.size() && std::iswdigit(text[i]) && i - start < maxDigits) {
        value = value * 10 + (text[i] - L'0');
        ++i;
    }
    return i > start;
}

// Param von TIMESTAMP: [+|-][d.]HH:mm:ss[.fffffff]. Leer ist erlaubt.
std::size_t ParseTimeSpan(const std::wstring& text, std::size_t start, long long& ticks) {
    std::size_t i = start;
    if (i < text.size() && (text[i] == L':' || text[i] == L'}')) {
        return start;
    }
    bool negative = false;
    if (i < text.size() && (text[i] == L'+' || text[i] == L'-')) {
        negative = text[i] == L'-';
        ++i;
    }
    long long first = 0;
    if (!ReadNumber(text, i, first, 8)) {
        return std::wstring::npos;
    }
    long long days = 0;
    long long hours = first;
    if (i < text.size() && text[i] == L'.') {
        ++i;
        days = first;
        if (!ReadNumber(text, i, hours, 2)) {
            return std::wstring::npos;
        }
    }
    long long minutes = 0;
    long long seconds = 0;
    if (i >= text.size() || text[i] != L':') {
        return std::wstring::npos;
    }
    ++i;
    if (!ReadNumber(text, i, minutes, 2) || i >= text.size() || text[i] != L':') {
        return std::wstring::npos;
    }
    ++i;
    if (!ReadNumber(text, i, seconds, 2)) {
        return std::wstring::npos;
    }
    long long fraction = 0;
    if (i < text.size() && text[i] == L'.') {
        ++i;
        const std::size_t fractionStart = i;
        if (!ReadNumber(text, i, fraction, 7)) {
            return std::wstring::npos;
        }
        for (std::size_t digits = i - fractionStart; digits < 7; ++digits) {
            fraction *= 10;
        }
    }
    if (hours > 23 || minutes > 59 || seconds > 59 || days > 100'000) {
        return std::wstring::npos;
    }
    ticks = ((days * 24 + hours) * 60 + minutes) * 60 * kTicksPerSecond + seconds * kTicksPerSecond + fraction;
    if (negative) {
        ticks = -ticks;
    }
    return i;
}

bool StartsMacro(const std::wstring& text, std::size_t i) {
    return i + 2 < text.size() && text[i] == L'{' && (text[i + 1] == L'x' || text[i + 1] == L'X') &&
           text[i + 2] == L':';
}

std::wstring Escape(const std::wstring& value, Target target) {
    switch (target) {
        case Target::Glob: return glob::EscapeLiteral(value);
        case Target::Regex: return EscapeRegex(value);
        case Target::Plain: break;
    }
    return value;
}

bool IsReferenceParam(const std::wstring& param) {
    if (param.empty()) {
        return false;
    }
    const bool number = std::iswdigit(param.front()) != 0;
    for (const wchar_t ch : param) {
        const bool digit = ch >= L'0' && ch <= L'9';
        const bool word = (ch >= L'A' && ch <= L'Z') || (ch >= L'a' && ch <= L'z') || ch == L'_';
        if (number ? !digit : !(digit || word)) {
            return false;
        }
    }
    return true;
}

// Parst und (wenn `now` gesetzt) expandiert.
ExpandResult Process(const std::wstring& text, Target target, const FILETIME* now, const ReferenceResolver* refs) {
    ExpandResult result;
    auto fail = [&](Problem::Kind kind, std::size_t offset, std::wstring detail = {}) {
        result.problem = Problem{kind, offset, std::move(detail)};
        return result;
    };

    for (std::size_t i = 0; i < text.size();) {
        if (!StartsMacro(text, i)) {
            result.text += text[i];
            ++i;
            continue;
        }
        const std::size_t open = i;
        std::size_t j = i + 3;
        const std::size_t nameStart = j;
        while (j < text.size() && std::iswalpha(text[j])) {
            ++j;
        }
        const std::wstring name = Upper(text.substr(nameStart, j - nameStart));
        if (j >= text.size()) {
            return fail(Problem::Kind::Unclosed, open);
        }
        if (IsReferenceMacroName(name)) {
            // [20] {x:TRIGGER:param}: Param bis zum "}".
            if (!refs) {
                return fail(Problem::Kind::UnknownMacro, open, text.substr(nameStart, j - nameStart));
            }
            if (text[j] != L':') {
                return fail(Problem::Kind::InvalidParam, j);
            }
            const std::size_t paramStart = j + 1;
            const std::size_t close = text.find(L'}', paramStart);
            if (close == std::wstring::npos) {
                return fail(Problem::Kind::Unclosed, open);
            }
            const std::wstring param = text.substr(paramStart, close - paramStart);
            if (!IsReferenceParam(param)) {
                return fail(Problem::Kind::InvalidParam, paramStart, param);
            }
            const std::optional<Reference> reference = (*refs)(param, text.substr(open, close - open + 1));
            if (!reference) {
                return fail(Problem::Kind::InvalidParam, paramStart, param);
            }
            result.text += reference->raw ? reference->value : Escape(reference->value, target);
            i = close + 1;
            continue;
        }
        Macro macro;
        if (name == L"DATE") {
            macro = Macro::Date;
        } else if (name == L"TIMESTAMP") {
            macro = Macro::Timestamp;
        } else if (name == L"TIMESTAMPUTC") {
            macro = Macro::TimestampUtc;
        } else {
            return fail(Problem::Kind::UnknownMacro, open, text.substr(nameStart, j - nameStart));
        }

        long long days = 0;
        long long offsetTicks = 0;
        std::wstring format = macro == Macro::Date ? L"yyyy-MM-dd" : L"yyyyMMdd-HHmmss";
        std::size_t formatBase = std::wstring::npos;  // Standardformat: keine Position.
        if (text[j] == L':') {
            ++j;
            const std::size_t paramStart = j;
            const std::size_t paramEnd = macro == Macro::Date ? ParseDays(text, j, days)
                                                              : ParseTimeSpan(text, j, offsetTicks);
            if (paramEnd == std::wstring::npos) {
                return fail(Problem::Kind::InvalidParam, paramStart);
            }
            j = paramEnd;
            if (j >= text.size()) {
                return fail(Problem::Kind::Unclosed, open);
            }
            if (text[j] == L':') {
                ++j;
                std::size_t k = j;
                while (k < text.size() && text[k] != L'}') {
                    k += text[k] == L'\\' ? 2 : 1;
                }
                if (k >= text.size()) {
                    return fail(Problem::Kind::Unclosed, open);
                }
                if (k > j) {
                    format = text.substr(j, k - j);
                    formatBase = j;
                }
                j = k;
            } else if (text[j] != L'}') {
                return fail(Problem::Kind::InvalidParam, paramStart);
            }
        } else if (text[j] != L'}') {
            return fail(Problem::Kind::UnknownMacro, open, text.substr(nameStart, j - nameStart + 1));
        }
        // text[j] == '}'.

        // Format auch ohne Zeit pruefen (Validate): mit einem festen Datum.
        long long utcTicks = 0;
        if (now) {
            utcTicks = ToTicks(*now);
        } else {
            SYSTEMTIME fixed{2000, 1, 6, 1, 0, 0, 0, 0};
            FILETIME fixedFile{};
            SystemTimeToFileTime(&fixed, &fixedFile);
            utcTicks = ToTicks(fixedFile);
        }
        std::wstring value;
        std::optional<Problem> formatProblem;
        const std::size_t base = formatBase == std::wstring::npos ? open : formatBase;
        if (macro == Macro::Date) {
            // Lokales Datum von heute, dann Kalendertage addieren.
            Moment local;
            if (!LocalMoment(utcTicks, local) ||
                !MomentFromTicks(utcTicks + local.utcOffsetMinutes * 60 * kTicksPerSecond + days * kTicksPerDay,
                                 local)) {
                return fail(Problem::Kind::InvalidParam, open);
            }
            FormatDate(format, base, local.fields, value, formatProblem);
        } else {
            Moment moment;
            const long long shifted = utcTicks + offsetTicks;
            const bool ok = macro == Macro::TimestampUtc ? MomentFromTicks(shifted, moment)
                                                         : LocalMoment(shifted, moment);
            if (!ok) {
                return fail(Problem::Kind::InvalidParam, open);
            }
            moment.utc = macro == Macro::TimestampUtc;
            FormatTimestamp(format, base, moment, value, formatProblem);
        }
        if (formatProblem) {
            result.problem = formatProblem;
            return result;
        }
        result.text += Escape(value, target);
        i = j + 1;
    }
    return result;
}

}  // namespace

bool IsReferenceMacroName(const std::wstring& name) {
    const std::wstring upper = Upper(name);
    return upper == L"TRIGGER" || upper == L"T";
}

bool ContainsMacro(const std::wstring& text) {
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (StartsMacro(text, i)) {
            return true;
        }
    }
    return false;
}

ExpandResult Expand(const std::wstring& text, Target target, const FILETIME& nowUtc) {
    return Process(text, target, &nowUtc, nullptr);
}

ExpandResult Expand(const std::wstring& text, Target target, const FILETIME& nowUtc, const ReferenceResolver& refs) {
    return Process(text, target, &nowUtc, &refs);
}

ExpandResult Expand(const std::wstring& text, Target target) {
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    return Process(text, target, &now, nullptr);
}

std::optional<Problem> Validate(const std::wstring& text) {
    return Process(text, Target::Plain, nullptr, nullptr).problem;
}

std::optional<Problem> Validate(const std::wstring& text, const ReferenceResolver& refs) {
    return Process(text, Target::Plain, nullptr, &refs).problem;
}

std::wstring EscapeRegex(const std::wstring& text) {
    std::wstring result;
    result.reserve(text.size());
    for (const wchar_t ch : text) {
        if (std::wcschr(L"\\^$.|?*+()[]{}", ch) != nullptr) {
            result += L'\\';
        }
        result += ch;
    }
    return result;
}

const std::vector<MacroInfo>& Catalog() {
    // Beispiele ohne ":" und "/" im Ergebnis - sie sollen als Dateiname
    // taugen.
    // "." im DATE-Format ist der Datumstrenner des Systems (z.B. "/" bei
    // en-US) - im Beispiel daher als "\." woertlich.
    static const std::vector<MacroInfo> catalog = {
        {L"DATE",
         L"{x:DATE}",
         {L"{x:DATE}", L"{x:DATE:-1}", L"{x:DATE::yyyyMMdd}", L"{x:DATE:-1:dd\\.MM\\.yyyy}", L"{x:DATE:+7:yy-MMM-dd}",
          L"{x:DATE::MMMM yyyy}"}},
        {L"TIMESTAMP",
         L"{x:TIMESTAMP}",
         {L"{x:TIMESTAMP}", L"{x:TIMESTAMP::yyyy-MM-dd_HH-mm}", L"{x:TIMESTAMP:-01:00:00:yyyyMMdd-HH}",
          L"{x:TIMESTAMP:-1.00:00:00:yyyyMMdd}", L"{x:TIMESTAMP::ddd dd MMM yyyy}"}},
        {L"TIMESTAMPUTC",
         L"{x:TIMESTAMPUTC}",
         {L"{x:TIMESTAMPUTC}", L"{x:TIMESTAMPUTC::yyyyMMdd\\THHmmssK}", L"{x:TIMESTAMPUTC:+02:00:00:HH}"}},
    };
    return catalog;
}

}  // namespace avtail::macros
