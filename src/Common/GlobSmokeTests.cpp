// Smoke-Tests der gemeinsamen Glob-Implementierung ([13]).
#include <windows.h>

#include <string>
#include <vector>

#include "FileCollector.h"
#include "Glob.h"
#include "SmokeTests.h"

namespace avtail {

namespace {

bool Expect(std::vector<std::wstring>& log, const wchar_t* what, const std::wstring& actual,
            const std::wstring& expected) {
    if (actual == expected) {
        return true;
    }
    log.push_back(std::wstring(L"  FAIL ") + what + L": got \"" + actual + L"\", expected \"" + expected + L"\"");
    return false;
}

std::wstring Yes(bool value) { return value ? L"yes" : L"no"; }

void MakeFile(const std::wstring& path, DWORD attributes = FILE_ATTRIBUTE_NORMAL) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, attributes, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
        CloseHandle(handle);
    }
}

void RemoveTreeGlob(const std::wstring& directory) {
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((directory + L"\\*").c_str(), &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = data.cFileName;
            if (name == L"." || name == L"..") {
                continue;
            }
            const std::wstring full = directory + L"\\" + name;
            SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
                RemoveDirectoryW(full.c_str());  // Junction: nur die Verknuepfung.
            } else if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                RemoveTreeGlob(full);
            } else {
                DeleteFileW(full.c_str());
            }
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    RemoveDirectoryW(directory.c_str());
}

// Die Treffer relativ zu `root`, mit "|" verbunden.
std::wstring Relative(const glob::ExpandResult& result, const std::wstring& root) {
    std::wstring text;
    for (const std::wstring& file : result.files) {
        if (!text.empty()) {
            text += L"|";
        }
        text += file.compare(0, root.size(), root) == 0 ? file.substr(root.size()) : L"<" + file + L">";
    }
    return text;
}

bool RunProcess(std::wstring commandLine) {
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr,
                        &startup, &info)) {
        return false;
    }
    WaitForSingleObject(info.hProcess, 30000);
    DWORD exitCode = 1;
    GetExitCodeProcess(info.hProcess, &exitCode);
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);
    return exitCode == 0;
}

}  // namespace

bool RunGlobSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[Glob]");
    bool ok = true;
    auto expect = [&](const wchar_t* what, const std::wstring& actual, const std::wstring& expected) {
        ok &= Expect(log, what, actual, expected);
    };
    auto match = [](const wchar_t* pattern, const wchar_t* text) { return Yes(glob::Match(pattern, text)); };

    // --- Abgleich.
    expect(L"class", match(L"app[123].log", L"APP2.log"), L"yes");
    expect(L"class miss", match(L"app[123].log", L"app4.log"), L"no");
    expect(L"range", match(L"[a-c]x", L"Bx"), L"yes");
    expect(L"range miss", match(L"[a-c]x", L"dx"), L"no");
    expect(L"negated", match(L"[!a-c]x", L"dx"), L"yes");
    expect(L"negated miss", match(L"[!a-c]x", L"ax"), L"no");
    expect(L"literal bracket", match(L"[[]x].log", L"[x].log"), L"yes");
    expect(L"bracket first in class", match(L"[]a]", L"]"), L"yes");
    expect(L"class not separator", match(L"a[\\/]b", L"a\\b"), L"no");
    expect(L"unclosed never matches", match(L"[abc", L"[abc"), L"no");
    expect(L"star", match(L"C:\\logs\\*.log", L"c:/LOGS/x.log"), L"yes");
    expect(L"star not across", match(L"C:\\*.log", L"C:\\logs\\x.log"), L"no");
    expect(L"double star", match(L"C:\\**\\x.log", L"C:\\a\\b\\x.log"), L"yes");
    expect(L"double star zero", match(L"C:\\**\\x.log", L"C:\\x.log"), L"yes");

    // --- Pruefung.
    {
        const auto problem = glob::Validate(L"ab[cd");
        expect(L"validate unclosed",
               Yes(problem && problem->kind == glob::Problem::Kind::UnclosedClass && problem->offset == 2), L"yes");
        const auto invalid = glob::Validate(L"a|b");
        expect(L"validate invalid char",
               Yes(invalid && invalid->kind == glob::Problem::Kind::InvalidCharacter && invalid->offset == 1), L"yes");
        expect(L"validate ok", Yes(glob::Validate(L"**\\[!.]*.log").has_value()), L"no");
        expect(L"validate escaped bracket", Yes(glob::Validate(L"[[]x]").has_value()), L"no");
    }
    expect(L"has wildcard", Yes(glob::HasWildcard(L"a[b")), L"yes");
    expect(L"no wildcard", Yes(glob::HasWildcard(L"C:\\a.log")), L"no");
    expect(L"escape literal", glob::EscapeLiteral(L"a[1]*?"), L"a[[]1][*][?]");
    expect(L"escaped matches", match(glob::EscapeLiteral(L"a[1].log").c_str(), L"a[1].log"), L"yes");

    // --- Natuerliche Sortierung.
    {
        std::vector<std::wstring> paths = {L"C:\\x\\app10.log", L"C:\\x\\App2.log", L"C:\\x\\app1.log"};
        glob::SortNatural(paths);
        expect(L"natural sort", paths[0] + L"|" + paths[1] + L"|" + paths[2],
               L"C:\\x\\app1.log|C:\\x\\App2.log|C:\\x\\app10.log");
    }

    // --- Expansion in einem Verzeichnisbaum.
    wchar_t tempBuffer[MAX_PATH + 1];
    GetTempPathW(MAX_PATH + 1, tempBuffer);
    const std::wstring root = std::wstring(tempBuffer) + L"AVTail_Glob_" + std::to_wstring(GetCurrentProcessId());
    RemoveTreeGlob(root);
    const std::wstring r = root + L"\\";
    CreateDirectoryW(root.c_str(), nullptr);
    for (const wchar_t* directory : {L"sub", L"sub\\deep", L"srv1", L"srv2", L".git", L"hid", L"dir.log"}) {
        CreateDirectoryW((r + directory).c_str(), nullptr);
    }
    SetFileAttributesW((r + L"hid").c_str(), FILE_ATTRIBUTE_HIDDEN);
    for (const wchar_t* file : {L"a.log", L"b.LOG", L"app2.log", L"app10.log", L".dot.log", L"x.txt", L"[x].log",
                                L"sub\\c.log", L"sub\\deep\\d.log", L"sub\\x.txt", L"srv1\\app.log", L"srv2\\app.log",
                                L".git\\e.log", L"hid\\f.log"}) {
        MakeFile(r + file);
    }
    MakeFile(r + L"h.log", FILE_ATTRIBUTE_HIDDEN);
    MakeFile(r + L"s.log", FILE_ATTRIBUTE_SYSTEM);

    auto expand = [&](const std::wstring& pattern) { return Relative(glob::Expand(pattern), r); };

    expect(L"expand star", expand(r + L"*.log"), L"[x].log|a.log|app2.log|app10.log|b.LOG");
    expect(L"expand dot explicit", expand(r + L".*.log"), L".dot.log");
    expect(L"expand hidden literal", expand(r + L"h.log"), L"h.log");
    expect(L"expand question", expand(r + L"app?.log"), L"app2.log");
    expect(L"expand class", expand(r + L"[ab].*"), L"a.log|b.LOG");
    expect(L"expand dir component", expand(r + L"srv*\\app.log"), L"srv1\\app.log|srv2\\app.log");
    expect(L"expand slash", expand(root + L"/srv*/app.log"), L"srv1\\app.log|srv2\\app.log");
    expect(L"expand double star",
           expand(r + L"**\\*.log"),
           L"[x].log|a.log|app2.log|app10.log|b.LOG|srv1\\app.log|srv2\\app.log|sub\\c.log|sub\\deep\\d.log");
    expect(L"expand double star end", expand(r + L"sub\\**"), L"sub\\c.log|sub\\deep\\d.log|sub\\x.txt");
    expect(L"expand double star twice no duplicates", expand(r + L"sub\\**\\**\\*.log"),
           L"sub\\c.log|sub\\deep\\d.log");
    expect(L"expand double star literal hidden", expand(r + L"**\\h.log"), L"h.log");
    expect(L"expand double star dot explicit", expand(r + L"**\\.*.log"), L".dot.log");
    expect(L"expand double star dir component", expand(r + L"**\\srv*\\app.log"), L"srv1\\app.log|srv2\\app.log");
    expect(L"expand dot dir explicit", expand(r + L".git\\*.log"), L".git\\e.log");
    expect(L"expand hidden dir literal", expand(r + L"hid\\*.log"), L"hid\\f.log");
    expect(L"expand hidden dir wildcard", expand(r + L"h*\\*.log"), L"");
    expect(L"expand none", expand(r + L"*.nothing"), L"");
    expect(L"expand missing dir", expand(r + L"missing\\*.log"), L"");
    expect(L"expand invalid", expand(r + L"[abc"), L"");
    {
        glob::ExpandOptions options;
        options.baseDirectory = root;
        expect(L"expand relative", Relative(glob::Expand(L"sub\\*.log", options), r), L"sub\\c.log");
        expect(L"expand relative dotdot", Relative(glob::Expand(L"sub\\..\\srv1\\*", options), r), L"srv1\\app.log");
    }
    {
        glob::ExpandOptions options;
        options.cancelled = []() { return true; };
        const glob::ExpandResult result = glob::Expand(r + L"**\\*.log", options);
        expect(L"expand cancelled", Yes(result.cancelled), L"yes");
    }
    {
        std::size_t directories = 0;
        glob::ExpandOptions options;
        options.progress = [&](std::size_t dirs, std::size_t) { directories = dirs; };
        glob::Expand(r + L"**\\*.log", options);
        expect(L"expand progress", Yes(directories >= 5), L"yes");
    }

    // Junction auf die Wurzel: "**" folgt ihr nicht (sonst Endlosschleife).
    const bool junction =
        RunProcess(L"cmd.exe /c mklink /J \"" + r + L"sub\\loop\" \"" + root + L"\" >nul");
    if (junction) {
        expect(L"expand junction not followed", expand(r + L"sub\\**\\*.log"), L"sub\\c.log|sub\\deep\\d.log");
    } else {
        log.push_back(L"  NOTE junction could not be created - skipped");
    }

    // Lange Pfade.
    {
        std::wstring deep = root + L"\\long";
        CreateDirectoryW(deep.c_str(), nullptr);
        const std::wstring segment(60, L'd');
        std::wstring extended = L"\\\\?\\" + deep;
        for (int i = 0; i < 5; ++i) {
            extended += L"\\" + segment;
            CreateDirectoryW(extended.c_str(), nullptr);
            deep += L"\\" + segment;
        }
        MakeFile(extended + L"\\long.log");
        const glob::ExpandResult result = glob::Expand(root + L"\\long\\**\\*.log");
        expect(L"expand long path", Yes(result.files.size() == 1 && result.files[0].size() > MAX_PATH), L"yes");
        expect(L"expand long path no prefix",
               Yes(!result.files.empty() && result.files[0].compare(0, 4, L"\\\\?\\") != 0), L"yes");
        // Aufraeumen (RemoveTreeGlob kennt keine langen Pfade).
        DeleteFileW((extended + L"\\long.log").c_str());
        for (int i = 0; i < 5; ++i) {
            RemoveDirectoryW(extended.c_str());
            extended.erase(extended.find_last_of(L'\\'));
        }
    }

    RemoveTreeGlob(root);
    log.push_back(ok ? L"  Glob OK" : L"  Glob FAILED");
    return ok;
}

bool RunFileCollectorSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[FileCollector]");
    bool ok = true;
    auto expect = [&](const wchar_t* what, const std::wstring& actual, const std::wstring& expected) {
        ok &= Expect(log, what, actual, expected);
    };

    wchar_t tempBuffer[MAX_PATH + 1];
    GetTempPathW(MAX_PATH + 1, tempBuffer);
    const std::wstring root =
        std::wstring(tempBuffer) + L"AVTail_Collect_" + std::to_wstring(GetCurrentProcessId());
    RemoveTreeGlob(root);
    const std::wstring r = root + L"\\";
    CreateDirectoryW(root.c_str(), nullptr);
    CreateDirectoryW((r + L"sub").c_str(), nullptr);
    CreateDirectoryW((r + L"hid").c_str(), nullptr);
    SetFileAttributesW((r + L"hid").c_str(), FILE_ATTRIBUTE_HIDDEN);
    for (const wchar_t* file : {L"a.log", L"b.log", L"app10.log", L"app9.log", L"[x].log", L"sub\\c.log",
                                L"sub\\d.txt", L"hid\\e.log"}) {
        MakeFile(r + file);
    }

    auto paths = [&](const CollectResult& result) {
        std::wstring text;
        for (const CollectedFile& file : result.files) {
            if (!text.empty()) {
                text += L"|";
            }
            const std::wstring relative =
                file.path.compare(0, r.size(), r) == 0 ? file.path.substr(r.size()) : L"<" + file.path + L">";
            text += relative + (file.fromPattern ? L"*" : L"") + (file.neverReopen ? L"!" : L"");
        }
        return text;
    };
    auto join = [](const std::vector<std::wstring>& list) {
        std::wstring text;
        for (const std::wstring& entry : list) {
            text += (text.empty() ? L"" : L"|") + entry;
        }
        return text;
    };
    auto kind = [](const OpenSpec& spec) {
        return spec.kind == OpenSpec::Kind::Glob ? std::wstring(L"glob") : std::wstring(L"path");
    };

    // Einordnen.
    expect(L"classify plain", kind(ClassifyArgument(L"a.log", false, root)), L"path");
    expect(L"classify star", kind(ClassifyArgument(L"*.log", false, root)), L"glob");
    expect(L"classify no-glob", kind(ClassifyArgument(L"*.log", true, root)), L"path");
    expect(L"classify existing bracket", kind(ClassifyArgument(L"[x].log", false, root)), L"path");
    expect(L"classify missing bracket", kind(ClassifyArgument(L"[y].log", false, root)), L"glob");
    SetEnvironmentVariableW(L"AVTAIL_COLLECT_TEST", root.c_str());
    expect(L"classify expands env", ClassifyArgument(L"%AVTAIL_COLLECT_TEST%\\*.log", false, L"").text,
           r + L"*.log");
    expect(L"classify path keeps env", ClassifyArgument(L"%AVTAIL_COLLECT_TEST%\\a.log", false, L"").text,
           L"%AVTAIL_COLLECT_TEST%\\a.log");

    // Reihenfolge der Angaben, natuerlich sortiert je Muster, Dubletten.
    {
        const std::vector<OpenSpec> specs = {
            ClassifyArgument(L"b.log", false, root),
            ClassifyArgument(L"app*.log", false, root),
            ClassifyArgument(L"*.log", false, root),
            ClassifyArgument(L"*.nothing", false, root),
            ClassifyArgument(L"missing.log", false, root),
        };
        const CollectResult result = CollectFiles(specs);
        expect(L"collect order", paths(result), L"b.log|app9.log*|app10.log*|[x].log*|a.log*|missing.log");
        expect(L"collect duplicates", join(result.duplicates),
               r + L"app9.log|" + r + L"app10.log|" + r + L"b.log");
        expect(L"collect no hits", join(result.patternsWithoutHits), L"*.nothing");
    }
    {
        // Gross-/Kleinschreibung und relative Pfadteile ergeben dieselbe Datei.
        const std::vector<OpenSpec> specs = {ClassifyArgument(L"A.LOG", false, root),
                                             ClassifyArgument(L"sub\\..\\a.log", false, root)};
        expect(L"collect duplicate case", paths(CollectFiles(specs)), L"A.LOG");
    }

    // Regex (Fast Open): relativ zum Ordner, versteckte Ordner uebergangen.
    {
        OpenSpec flat;
        flat.kind = OpenSpec::Kind::Regex;
        flat.text = L"^app\\d+\\.log$";
        flat.folder = root;
        flat.neverReopen = true;
        expect(L"regex flat", paths(CollectFiles({flat})), L"app9.log*!|app10.log*!");

        OpenSpec deep;
        deep.kind = OpenSpec::Kind::Regex;
        deep.text = L"\\.log$";
        deep.folder = L"%AVTAIL_COLLECT_TEST%";
        deep.recursive = true;
        expect(L"regex recursive", paths(CollectFiles({deep})),
               L"[x].log*|a.log*|app9.log*|app10.log*|b.log*|sub\\c.log*");

        OpenSpec relative;
        relative.kind = OpenSpec::Kind::Regex;
        relative.text = L"^sub\\\\";
        relative.folder = L".";
        relative.baseDirectory = root;
        relative.recursive = true;
        expect(L"regex relative path", paths(CollectFiles({relative})), L"sub\\c.log*|sub\\d.txt*");

        OpenSpec none;
        none.kind = OpenSpec::Kind::Regex;
        none.text = L"\\.nothing$";
        none.folder = root;
        const CollectResult result = CollectFiles({none});
        expect(L"regex no hits", join(result.patternsWithoutHits), r + L" \\.nothing$");

        OpenSpec invalid = none;
        invalid.text = L"(";
        expect(L"regex invalid no files", paths(CollectFiles({invalid})), L"");
    }
    {
        CollectOptions options;
        options.cancelled = []() { return true; };
        const CollectResult result = CollectFiles({ClassifyArgument(L"**\\*.log", false, root)}, options);
        expect(L"collect cancelled", Yes(result.cancelled), L"yes");
        expect(L"collect cancelled no hint", join(result.patternsWithoutHits), L"");
    }
    SetEnvironmentVariableW(L"AVTAIL_COLLECT_TEST", nullptr);

    RemoveTreeGlob(root);
    log.push_back(ok ? L"  FileCollector OK" : L"  FileCollector FAILED");
    return ok;
}

}  // namespace avtail
