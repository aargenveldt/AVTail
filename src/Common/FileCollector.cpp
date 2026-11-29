#include "FileCollector.h"

#include <windows.h>

#include <set>

#include "Glob.h"
#include "LongPath.h"
#include "Matcher.h"

namespace avtail {

namespace {

// Vergleich ohne Gross-/Kleinschreibung fuer die Dubletten-Erkennung.
struct LessIgnoreCase {
    bool operator()(const std::wstring& a, const std::wstring& b) const {
        return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()),
                                    TRUE) == CSTR_LESS_THAN;
    }
};

bool FileExists(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(ToExtendedLengthPath(path).c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::wstring WithSeparator(std::wstring directory) {
    if (!directory.empty() && directory.back() != L'\\' && directory.back() != L'/') {
        directory += L'\\';
    }
    return directory;
}

// Regex-Eintrag (Fast Open): die Dateien unter `folder`, deren Pfad relativ
// zu `folder` der Ausdruck trifft. Versteckte und Systemeintraege werden
// uebergangen, Junctions beim Abstieg nicht betreten.
class RegexCollector {
public:
    RegexCollector(const CompiledMatcher& matcher, bool recursive, const CollectOptions& options)
        : matcher_(matcher), recursive_(recursive), options_(options) {}

    bool Run(const std::wstring& folder, std::vector<std::wstring>& files) {
        Walk(WithSeparator(folder), std::wstring(), files);
        return cancelled_;
    }

private:
    void Walk(const std::wstring& directory, const std::wstring& relative, std::vector<std::wstring>& files) {
        if (options_.cancelled && options_.cancelled()) {
            cancelled_ = true;
        }
        if (cancelled_) {
            return;
        }
        ++directories_;
        if (options_.progress) {
            options_.progress(directories_, files.size());
        }
        WIN32_FIND_DATAW data{};
        HANDLE find = FindFirstFileExW(ToExtendedLengthPath(directory + L"*").c_str(), FindExInfoBasic, &data,
                                       FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (find == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND && options_.unreadable) {
                options_.unreadable(directory, error);
            }
            return;
        }
        std::vector<std::wstring> subdirectories;
        const WordBoundaryClassifier boundaries{WordBoundaryConfig{}};
        do {
            const std::wstring name = data.cFileName;
            if (name == L"." || name == L".." ||
                (data.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0) {
                continue;
            }
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                if (recursive_ && (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
                    subdirectories.push_back(name);
                }
            } else if (matcher_.HasMatch(relative + name, boundaries)) {
                files.push_back(directory + name);
            }
        } while (FindNextFileW(find, &data));
        FindClose(find);
        for (const std::wstring& subdirectory : subdirectories) {
            Walk(directory + subdirectory + L"\\", relative + subdirectory + L"\\", files);
        }
    }

    const CompiledMatcher& matcher_;
    bool recursive_;
    const CollectOptions& options_;
    std::size_t directories_ = 0;
    bool cancelled_ = false;
};

}  // namespace

std::wstring ExpandEnvironment(const std::wstring& text) {
    if (text.find(L'%') == std::wstring::npos) {
        return text;
    }
    const DWORD needed = ExpandEnvironmentStringsW(text.c_str(), nullptr, 0);
    if (needed == 0) {
        return text;
    }
    std::wstring result(needed, L'\0');
    const DWORD written = ExpandEnvironmentStringsW(text.c_str(), result.data(), needed);
    if (written == 0 || written > needed) {
        return text;
    }
    result.resize(written - 1);
    return result;
}

std::wstring DescribeOpenSpec(const OpenSpec& spec) {
    std::wstring text;
    switch (spec.kind) {
        case OpenSpec::Kind::Path: text = L"file \"" + spec.text + L"\""; break;
        case OpenSpec::Kind::Glob: text = L"glob \"" + spec.text + L"\""; break;
        case OpenSpec::Kind::Regex:
            text = L"regex \"" + spec.text + L"\" in \"" + spec.folder + L"\"" +
                   (spec.recursive ? L" with subfolders" : L"");
            break;
    }
    if (!spec.baseDirectory.empty()) {
        text += L", relative to \"" + spec.baseDirectory + L"\"";
    }
    if (spec.neverReopen) {
        text += L", never reopen";
    }
    if (spec.view > 0) {
        text += L", view " + std::to_wstring(spec.view);
    }
    return text;
}

OpenSpec ClassifyArgument(const std::wstring& argument, bool noGlob, const std::wstring& baseDirectory) {
    OpenSpec spec;
    spec.text = argument;
    spec.baseDirectory = baseDirectory;
    if (noGlob || !glob::HasWildcard(argument)) {
        return spec;
    }
    // "[" ist in Dateinamen erlaubt ("*" und "?" nicht): eine Datei mit
    // genau diesem Namen wird direkt geoeffnet.
    if (argument.find_first_of(L"*?") == std::wstring::npos &&
        FileExists(glob::MakeAbsolute(argument, baseDirectory))) {
        return spec;
    }
    spec.kind = OpenSpec::Kind::Glob;
    spec.text = ExpandEnvironment(argument);
    return spec;
}

CollectResult CollectFiles(const std::vector<OpenSpec>& specs, const CollectOptions& options) {
    CollectResult result;
    std::set<std::wstring, LessIgnoreCase> seen;

    auto add = [&](const std::wstring& path, const OpenSpec& spec, bool fromPattern) {
        // [17] Dieselbe Datei in beiden Ansichten ist gewollt.
        if (!seen.insert(std::to_wstring(spec.view) + L"|" + path).second) {
            result.duplicates.push_back(path);
            return;
        }
        result.files.push_back({path, fromPattern, spec.neverReopen, spec.view});
    };

    for (const OpenSpec& spec : specs) {
        if (result.cancelled) {
            break;
        }
        switch (spec.kind) {
            case OpenSpec::Kind::Path:
                add(glob::MakeAbsolute(spec.text, ExpandEnvironment(spec.baseDirectory)), spec, false);
                break;
            case OpenSpec::Kind::Glob: {
                glob::ExpandOptions expandOptions;
                expandOptions.baseDirectory = ExpandEnvironment(spec.baseDirectory);
                expandOptions.cancelled = options.cancelled;
                expandOptions.progress = options.progress;
                expandOptions.unreadable = options.unreadable;
                const glob::ExpandResult expanded = glob::Expand(spec.text, expandOptions);
                result.cancelled = expanded.cancelled;
                if (expanded.files.empty() && !expanded.cancelled) {
                    result.patternsWithoutHits.push_back(spec.text);
                }
                for (const std::wstring& file : expanded.files) {
                    add(file, spec, true);
                }
                break;
            }
            case OpenSpec::Kind::Regex: {
                const std::wstring folder =
                    glob::MakeAbsolute(ExpandEnvironment(spec.folder), ExpandEnvironment(spec.baseDirectory));
                CompiledMatcher matcher(SearchPattern{SearchMode::Regex, spec.text, /*caseInsensitive=*/true, false},
                                        L"Fast-Open-Eintrag");
                std::vector<std::wstring> files;
                if (matcher.IsValid()) {
                    result.cancelled = RegexCollector(matcher, spec.recursive, options).Run(folder, files);
                }
                glob::SortNatural(files);
                if (files.empty() && !result.cancelled) {
                    result.patternsWithoutHits.push_back(WithSeparator(folder) + L" " + spec.text);
                }
                for (const std::wstring& file : files) {
                    add(file, spec, true);
                }
                break;
            }
        }
    }
    return result;
}

}  // namespace avtail
