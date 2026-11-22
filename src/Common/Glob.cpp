#include "Glob.h"

#include <windows.h>

#include <shlwapi.h>

#include <algorithm>
#include <set>

#include "LongPath.h"

namespace avtail::glob {

namespace {

bool IsSeparator(wchar_t ch) { return ch == L'\\' || ch == L'/'; }

// "/" -> "\", Grossbuchstaben (Vergleich ohne Gross-/Kleinschreibung).
std::wstring Normalize(const std::wstring& text) {
    std::wstring result = text;
    for (wchar_t& ch : result) {
        if (ch == L'/') {
            ch = L'\\';
        }
    }
    if (!result.empty()) {
        CharUpperBuffW(result.data(), static_cast<DWORD>(result.size()));
    }
    return result;
}

// Ende der Klasse, die bei `open` ("[") beginnt: Index nach dem "]", oder
// npos, wenn sie nicht geschlossen ist.
std::size_t ClassEnd(const std::wstring& pattern, std::size_t open) {
    std::size_t i = open + 1;
    if (i < pattern.size() && pattern[i] == L'!') {
        ++i;
    }
    if (i < pattern.size() && pattern[i] == L']') {
        ++i;  // "]" direkt am Anfang gehoert zur Klasse.
    }
    while (i < pattern.size() && pattern[i] != L']') {
        ++i;
    }
    return i < pattern.size() ? i + 1 : std::wstring::npos;
}

// Passt `ch` auf die Klasse pattern[open, end)?
bool ClassMatches(const std::wstring& pattern, std::size_t open, std::size_t end, wchar_t ch) {
    if (ch == L'\\') {
        return false;
    }
    std::size_t i = open + 1;
    bool negated = false;
    if (pattern[i] == L'!') {
        negated = true;
        ++i;
    }
    const std::size_t last = end - 1;  // Das schliessende "]".
    bool found = false;
    bool first = true;
    while (i < last) {
        const wchar_t low = pattern[i];
        if (!first && low == L']') {
            break;
        }
        first = false;
        if (i + 2 < last && pattern[i + 1] == L'-') {
            const wchar_t high = pattern[i + 2];
            found |= ch >= low && ch <= high;
            i += 3;
        } else {
            found |= ch == low;
            ++i;
        }
    }
    return found != negated;
}

// Abgleich mit Memo ueber (Musterposition, Textposition) - linear genug
// auch fuer "*"/"**"-reiche Muster. Beide Seiten bereits normalisiert.
class Matcher {
public:
    Matcher(const std::wstring& pattern, const std::wstring& text)
        : p_(pattern), t_(text), memo_((p_.size() + 1) * (t_.size() + 1), -1) {}

    bool Match() { return Match(0, 0); }

private:
    bool Match(std::size_t pi, std::size_t ti) {
        signed char& cached = memo_[pi * (t_.size() + 1) + ti];
        if (cached < 0) {
            cached = Compute(pi, ti) ? 1 : 0;
        }
        return cached != 0;
    }

    bool Compute(std::size_t pi, std::size_t ti) {
        if (pi == p_.size()) {
            return ti == t_.size();
        }
        const wchar_t ch = p_[pi];
        if (ch == L'*' && pi + 1 < p_.size() && p_[pi + 1] == L'*') {
            std::size_t next = pi + 2;
            while (next < p_.size() && p_[next] == L'*') {
                ++next;
            }
            // "**\" auch auf kein Verzeichnis.
            if (next < p_.size() && p_[next] == L'\\' && Match(next + 1, ti)) {
                return true;
            }
            for (std::size_t k = ti; k <= t_.size(); ++k) {
                if (Match(next, k)) {
                    return true;
                }
            }
            return false;
        }
        if (ch == L'*') {
            for (std::size_t k = ti;; ++k) {
                if (Match(pi + 1, k)) {
                    return true;
                }
                if (k == t_.size() || t_[k] == L'\\') {
                    return false;
                }
            }
        }
        if (ti == t_.size()) {
            return false;
        }
        if (ch == L'?') {
            return t_[ti] != L'\\' && Match(pi + 1, ti + 1);
        }
        if (ch == L'[') {
            const std::size_t end = ClassEnd(p_, pi);
            return end != std::wstring::npos && ClassMatches(p_, pi, end, t_[ti]) && Match(end, ti + 1);
        }
        return ch == t_[ti] && Match(pi + 1, ti + 1);
    }

    const std::wstring& p_;
    const std::wstring& t_;
    std::vector<signed char> memo_;
};

// --- Expansion ---------------------------------------------------------------

bool IsHiddenEntry(const WIN32_FIND_DATAW& data) {
    return (data.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0 ||
           data.cFileName[0] == L'.';
}

}  // namespace

std::wstring MakeAbsolute(const std::wstring& pattern, const std::wstring& baseDirectory) {
    std::wstring normalized = pattern;
    std::replace(normalized.begin(), normalized.end(), L'/', L'\\');
    const bool absolute = (normalized.size() >= 2 && normalized[1] == L':') ||
                          (normalized.size() >= 1 && normalized[0] == L'\\');
    std::wstring combined = normalized;
    if (!absolute) {
        std::wstring base = baseDirectory;
        if (base.empty()) {
            const DWORD length = GetCurrentDirectoryW(0, nullptr);
            base.resize(length);
            base.resize(GetCurrentDirectoryW(length, base.data()));
        }
        if (!base.empty() && !IsSeparator(base.back())) {
            base += L'\\';
        }
        combined = base + normalized;
    }
    // "." und ".." aufloesen; GetFullPathNameW laesst Wildcards stehen.
    const DWORD needed = GetFullPathNameW(combined.c_str(), 0, nullptr, nullptr);
    if (needed == 0) {
        return combined;
    }
    std::wstring full(needed, L'\0');
    const DWORD written = GetFullPathNameW(combined.c_str(), needed, full.data(), nullptr);
    if (written == 0 || written >= needed) {
        return combined;
    }
    full.resize(written);
    return full;
}

namespace {

class Expander {
public:
    Expander(const ExpandOptions& options, ExpandResult& result) : options_(options), result_(result) {}

    void Run(const std::wstring& root, const std::vector<std::wstring>& components) {
        components_ = components;
        Walk(root, 0);
    }

private:
    bool Cancelled() {
        if (!result_.cancelled && options_.cancelled && options_.cancelled()) {
            result_.cancelled = true;
        }
        return result_.cancelled;
    }

    void AddFile(const std::wstring& path) {
        result_.files.push_back(path);
    }

    // Alle Eintraege von `directory` (mit "\" am Ende).
    template <typename Visit>
    void ForEachEntry(const std::wstring& directory, Visit visit) {
        ++directories_;
        if (options_.progress) {
            options_.progress(directories_, result_.files.size());
        }
        WIN32_FIND_DATAW data{};
        HANDLE find = FindFirstFileExW(ToExtendedLengthPath(directory + L"*").c_str(), FindExInfoBasic, &data,
                                       FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (find == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            // Jedes Verzeichnis hoechstens einmal melden ("**\srv*\..." liest
            // manche Verzeichnisse zweimal).
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND && error != ERROR_NO_MORE_FILES &&
                options_.unreadable && reported_.insert(directory).second) {
                options_.unreadable(directory, error);
            }
            return;
        }
        do {
            if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) {
                continue;
            }
            visit(data);
        } while (!Cancelled() && FindNextFileW(find, &data));
        FindClose(find);
    }

    // `directory` endet mit "\".
    void Walk(const std::wstring& directory, std::size_t index) {
        if (Cancelled() || index >= components_.size()) {
            return;
        }
        const std::wstring& component = components_[index];
        const bool last = index + 1 == components_.size();

        if (component == L"**") {
            // Der haeufigste Fall "**\*.log": der Dateiname wird in derselben
            // Aufzaehlung geprueft, die auch die Unterordner liefert - jedes
            // Verzeichnis wird nur einmal gelesen.
            const bool fileFollows = index + 2 == components_.size() && components_[index + 1] != L"**";
            std::wstring fileNormalized;
            bool fileExplicit = false;
            if (fileFollows) {
                const std::wstring& file = components_[index + 1];
                fileNormalized = Normalize(file);
                fileExplicit = file[0] == L'.' || !HasWildcard(file);
            }
            // Keine Ebene (wenn nicht oben schon mit erledigt) ...
            if (!last && !fileFollows) {
                Walk(directory, index + 1);
            }
            // ... oder beliebig viele: rekursiv, ohne Verknuepfungen/
            // Junctions (keine Endlosschleifen) und ohne versteckte Ordner.
            std::vector<std::wstring> subdirectories;
            ForEachEntry(directory, [&](const WIN32_FIND_DATAW& data) {
                if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                    if ((data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0 && !IsHiddenEntry(data)) {
                        subdirectories.push_back(directory + data.cFileName + L"\\");
                    }
                    return;
                }
                if (last) {
                    if (!IsHiddenEntry(data)) {
                        AddFile(directory + data.cFileName);
                    }
                } else if (fileFollows && (fileExplicit || !IsHiddenEntry(data)) &&
                           Matcher(fileNormalized, Normalize(data.cFileName)).Match()) {
                    AddFile(directory + data.cFileName);
                }
            });
            for (const std::wstring& subdirectory : subdirectories) {
                Walk(subdirectory, index);
            }
            return;
        }

        if (!HasWildcard(component)) {
            const std::wstring path = directory + component;
            const DWORD attributes = GetFileAttributesW(ToExtendedLengthPath(path).c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES) {
                return;
            }
            const bool isDirectory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (last) {
                if (!isDirectory) {
                    AddFile(path);
                }
            } else if (isDirectory) {
                Walk(path + L"\\", index + 1);
            }
            return;
        }

        // Ein Bestandteil mit Wildcards. Versteckte Eintraege nur, wenn er
        // selbst mit "." beginnt.
        const std::wstring normalized = Normalize(component);
        const bool explicitDot = component[0] == L'.';
        std::vector<std::wstring> subdirectories;
        ForEachEntry(directory, [&](const WIN32_FIND_DATAW& data) {
            if (IsHiddenEntry(data) && !explicitDot) {
                return;
            }
            if (!Matcher(normalized, Normalize(data.cFileName)).Match()) {
                return;
            }
            const bool isDirectory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (last) {
                if (!isDirectory) {
                    AddFile(directory + data.cFileName);
                }
            } else if (isDirectory) {
                subdirectories.push_back(directory + data.cFileName + L"\\");
            }
        });
        for (const std::wstring& subdirectory : subdirectories) {
            Walk(subdirectory, index + 1);
        }
    }

    const ExpandOptions& options_;
    ExpandResult& result_;
    std::vector<std::wstring> components_;
    std::size_t directories_ = 0;
    std::set<std::wstring> reported_;
};

}  // namespace

std::optional<Problem> Validate(const std::wstring& pattern) {
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const wchar_t ch = pattern[i];
        if (ch < 0x20 || ch == L'<' || ch == L'>' || ch == L'"' || ch == L'|') {
            Problem problem;
            problem.kind = Problem::Kind::InvalidCharacter;
            problem.character = ch;
            problem.offset = i;
            return problem;
        }
        if (ch == L'[') {
            const std::size_t end = ClassEnd(pattern, i);
            if (end == std::wstring::npos) {
                Problem problem;
                problem.kind = Problem::Kind::UnclosedClass;
                problem.character = ch;
                problem.offset = i;
                return problem;
            }
            // Auch in der Klasse keine unzulaessigen Zeichen.
            for (std::size_t k = i + 1; k < end; ++k) {
                const wchar_t inner = pattern[k];
                if (inner < 0x20 || inner == L'<' || inner == L'>' || inner == L'"' || inner == L'|') {
                    Problem problem;
                    problem.kind = Problem::Kind::InvalidCharacter;
                    problem.character = inner;
                    problem.offset = k;
                    return problem;
                }
            }
            i = end - 1;
        }
    }
    return std::nullopt;
}

bool HasWildcard(const std::wstring& text) {
    return text.find_first_of(L"*?[") != std::wstring::npos;
}

bool Match(const std::wstring& pattern, const std::wstring& text) {
    if (Validate(pattern)) {
        return false;
    }
    const std::wstring p = Normalize(pattern);
    const std::wstring t = Normalize(text);
    return Matcher(p, t).Match();
}

std::wstring EscapeLiteral(const std::wstring& text) {
    std::wstring result;
    result.reserve(text.size());
    for (const wchar_t ch : text) {
        if (ch == L'[' || ch == L'*' || ch == L'?') {
            result += L'[';
            result += ch;
            result += L']';
        } else {
            result += ch;
        }
    }
    return result;
}

ExpandResult Expand(const std::wstring& pattern, const ExpandOptions& options) {
    ExpandResult result;
    if (pattern.empty() || Validate(pattern)) {
        return result;
    }
    const std::wstring absolute = MakeAbsolute(pattern, options.baseDirectory);

    // Wurzel: Laufwerk "C:\" bzw. Freigabe "\\server\share\".
    std::size_t rootEnd = 0;
    if (absolute.size() >= 2 && absolute[0] == L'\\' && absolute[1] == L'\\') {
        std::size_t separators = 0;
        rootEnd = 2;
        while (rootEnd < absolute.size() && separators < 2) {
            if (absolute[rootEnd] == L'\\') {
                ++separators;
            }
            ++rootEnd;
        }
        if (separators < 2) {
            return result;  // "\\server" allein.
        }
    } else if (absolute.size() >= 3 && absolute[1] == L':' && absolute[2] == L'\\') {
        rootEnd = 3;
    } else {
        return result;
    }
    const std::wstring root = absolute.substr(0, rootEnd);

    std::vector<std::wstring> components;
    std::size_t start = rootEnd;
    while (start <= absolute.size()) {
        std::size_t end = absolute.find(L'\\', start);
        if (end == std::wstring::npos) {
            end = absolute.size();
        }
        if (end > start) {
            components.push_back(absolute.substr(start, end - start));
        }
        start = end + 1;
    }
    if (components.empty()) {
        return result;
    }
    // Ein Wildcard in der Wurzel (Laufwerk/Freigabe) wird nicht expandiert.
    if (HasWildcard(root)) {
        return result;
    }

    Expander(options, result).Run(root, components);

    // Dubletten ("**\**", mehrere Wege) entfernen, natuerlich sortieren.
    SortNatural(result.files);
    result.files.erase(std::unique(result.files.begin(), result.files.end(),
                                   [](const std::wstring& a, const std::wstring& b) {
                                       return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(),
                                                                   static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
                                   }),
                       result.files.end());
    return result;
}

bool NaturalLess(const std::wstring& a, const std::wstring& b) {
    return StrCmpLogicalW(a.c_str(), b.c_str()) < 0;
}

void SortNatural(std::vector<std::wstring>& paths) {
    std::stable_sort(paths.begin(), paths.end(), NaturalLess);
}

}  // namespace avtail::glob
