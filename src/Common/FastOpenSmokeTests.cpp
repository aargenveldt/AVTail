// Smoke-Tests des Fast-Open-Modells ([13]).
#include <windows.h>

#include <string>
#include <vector>

#include "FastOpen.h"
#include "FileCollector.h"
#include "SmokeTests.h"

namespace avtail {

namespace {

// 2026-03-05 14:07:09 UTC.
FILETIME FastOpenNow() {
    SYSTEMTIME fields{2026, 3, 4, 5, 14, 7, 9, 0};
    FILETIME time{};
    SystemTimeToFileTime(&fields, &time);
    return time;
}

void Touch(const std::wstring& path) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
        CloseHandle(handle);
    }
}

void RemoveTreeFastOpen(const std::wstring& directory) {
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((directory + L"\\*").c_str(), &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = data.cFileName;
            if (name == L"." || name == L"..") {
                continue;
            }
            const std::wstring full = directory + L"\\" + name;
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                RemoveTreeFastOpen(full);
            } else {
                DeleteFileW(full.c_str());
            }
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    RemoveDirectoryW(directory.c_str());
}

FastOpenGroup Group(const std::wstring& id, const std::wstring& name, bool enabled = true) {
    FastOpenGroup group;
    group.id = id;
    group.name = name;
    group.enabled = enabled;
    return group;
}

FastOpenEntry GlobEntry(const std::wstring& pattern) {
    FastOpenEntry entry;
    entry.pattern = pattern;
    return entry;
}

FastOpenEntry RegexEntry(const std::wstring& folder, const std::wstring& pattern, bool recursive) {
    FastOpenEntry entry;
    entry.kind = FastOpenEntry::Kind::Regex;
    entry.folder = folder;
    entry.pattern = pattern;
    entry.recursive = recursive;
    return entry;
}

}  // namespace

bool RunFastOpenSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[FastOpen]");
    bool ok = true;
    auto check = [&](bool condition, const std::wstring& what) {
        if (!condition) {
            log.push_back(L"  FAIL " + what);
            ok = false;
        }
    };
    auto expect = [&](const std::wstring& what, const std::wstring& actual, const std::wstring& expected) {
        check(actual == expected, what + L": got \"" + actual + L"\", expected \"" + expected + L"\"");
    };
    const FILETIME now = FastOpenNow();

    // Namen und Sortierung.
    {
        std::vector<FastOpenGroup> groups{Group(L"1", L"Server10"), Group(L"2", L" server2 "),
                                          Group(L"3", L"Alpha", false), Group(L"4", L"beta")};
        check(FastOpenNameTaken(groups, L"SERVER2", L""), L"name taken (case, trim)");
        check(!FastOpenNameTaken(groups, L"server2", L"2"), L"name taken except own id");
        check(!FastOpenNameTaken(groups, L"server", L""), L"name not taken");
        expect(L"TrimFastOpenName", TrimFastOpenName(L" \tA b \t"), L"A b");
        check(FindFastOpenGroupByName(groups, L"ALPHA ") == 2, L"find by name");
        check(FindFastOpenGroupByName(groups, L"gamma") == -1, L"find unknown name");
        check(FindFastOpenGroupById(groups, L"4") == 3 && FindFastOpenGroupById(groups, L"9") == -1, L"find by id");
        std::wstring order;
        for (int index : FastOpenSortedOrder(groups, false)) {
            order += groups[index].id;
        }
        expect(L"sorted all", order, L"3421");
        order.clear();
        for (int index : FastOpenSortedOrder(groups, true)) {
            order += groups[index].id;
        }
        expect(L"sorted enabled", order, L"421");
        groups.push_back(Group(L"5", L"beta (Copy)"));
        expect(L"unique name", UniqueFastOpenName(groups, [](int n) {
                   return n == 1 ? std::wstring(L"beta (Copy)") : L"beta (Copy " + std::to_wstring(n) + L")";
               }),
               L"beta (Copy 2)");
    }

    // Pruefung der Textfelder.
    {
        const FastOpenTextCheck glob = CheckFastOpenPattern(FastOpenEntry::Kind::Glob, L"app_{x:DATE:}*.log", now);
        check(glob.Ok() && glob.expanded.size() == 19, L"glob with macro ok: " + glob.expanded);
        const FastOpenTextCheck macro = CheckFastOpenPattern(FastOpenEntry::Kind::Glob, L"a{x:NOPE}", now);
        check(macro.macro && macro.macro->kind == macros::Problem::Kind::UnknownMacro && macro.macro->offset == 1,
              L"macro problem");
        const FastOpenTextCheck unclosed = CheckFastOpenPattern(FastOpenEntry::Kind::Glob, L"a[bc", now);
        check(!unclosed.macro && unclosed.syntax &&
                  unclosed.syntax->kind == PathPatternProblem::Kind::UnclosedClass,
              L"glob unclosed class");
        const FastOpenTextCheck regex = CheckFastOpenPattern(FastOpenEntry::Kind::Regex, L"(", now);
        check(regex.syntax && regex.syntax->kind == PathPatternProblem::Kind::Regex, L"regex syntax");
        const FastOpenTextCheck escaped =
            CheckFastOpenPattern(FastOpenEntry::Kind::Regex, L"^x_{x:TIMESTAMPUTC::yyyy.MM}$", now);
        expect(L"regex escaped", escaped.expanded, L"^x_2026\\.03$");
        const FastOpenTextCheck globEscaped =
            CheckFastOpenPattern(FastOpenEntry::Kind::Glob, L"{x:TIMESTAMPUTC::[yyyy]}", now);
        expect(L"glob escaped", globEscaped.expanded, L"[[]2026]");
        const FastOpenTextCheck folder = CheckFastOpenFolder(L"C:\\logs\\*", now);
        check(folder.syntax && folder.syntax->kind == PathPatternProblem::Kind::InvalidCharacter &&
                  folder.syntax->character == L'*' && folder.syntax->offset == 8,
              L"folder wildcard");
        SetEnvironmentVariableW(L"AVTAIL_FO_TEST", L"D:\\x");
        expect(L"folder env+macro", CheckFastOpenFolder(L"%AVTAIL_FO_TEST%\\{x:TIMESTAMPUTC::yyyy}", now).expanded,
               L"D:\\x\\2026");
        SetEnvironmentVariableW(L"AVTAIL_FO_TEST", nullptr);
    }

    // Aufloesen und Einsammeln.
    {
        wchar_t tempBuffer[MAX_PATH + 1];
        GetTempPathW(MAX_PATH + 1, tempBuffer);
        const std::wstring root =
            std::wstring(tempBuffer) + L"AVTail_FastOpen_" + std::to_wstring(GetCurrentProcessId());
        RemoveTreeFastOpen(root);
        const std::wstring r = root + L"\\";
        CreateDirectoryW(root.c_str(), nullptr);
        CreateDirectoryW((r + L"base").c_str(), nullptr);
        CreateDirectoryW((r + L"base\\sub").c_str(), nullptr);
        CreateDirectoryW((r + L"base\\sub\\deep").c_str(), nullptr);
        for (const wchar_t* file : {L"base\\a.log", L"base\\b.txt", L"base\\c.txt", L"base\\app_20260305.log",
                                    L"base\\sub\\x_2026.03.log", L"base\\sub\\x_2026x03.log",
                                    L"base\\sub\\deep\\y_2026.03.log"}) {
            Touch(r + file);
        }

        FastOpenGroup group = Group(L"g", L"G");
        group.baseFolder = L"base";  // relativ zu startDirectory.
        group.entries = {GlobEntry(L"a.log"),
                         GlobEntry(L"*.txt"),
                         GlobEntry(L""),
                         GlobEntry(L"{x:BAD}"),
                         GlobEntry(L"app_{x:TIMESTAMPUTC::yyyyMMdd}.log"),
                         RegexEntry(L"sub", L"_{x:TIMESTAMPUTC::yyyy.MM}\\.log$", false),
                         RegexEntry(L"sub", L"y_{x:TIMESTAMPUTC::yyyy.MM}", true),
                         RegexEntry(L"sub\\*", L"x", false),
                         GlobEntry(L"missing.log")};
        const FastOpenResolution resolution = ResolveFastOpenGroup(group, root, now);
        check(resolution.specs.size() == 6, L"spec count " + std::to_wstring(resolution.specs.size()));
        check(resolution.skipped.size() == 3, L"skipped count " + std::to_wstring(resolution.skipped.size()));
        if (resolution.skipped.size() == 3) {
            check(resolution.skipped[0].entry == 2 && resolution.skipped[0].check.Ok(), L"skipped empty");
            check(resolution.skipped[1].entry == 3 && resolution.skipped[1].check.macro.has_value(),
                  L"skipped macro");
            check(resolution.skipped[2].entry == 7 &&
                      resolution.skipped[2].field == FastOpenSkipped::Field::Folder,
                  L"skipped folder");
        }
        bool allNeverReopen = true;
        for (const OpenSpec& spec : resolution.specs) {
            allNeverReopen &= spec.neverReopen;
        }
        check(allNeverReopen, L"neverReopen");
        // [17] Ohne Angabe die erste Ansicht.
        bool allFirstView = true;
        for (const OpenSpec& spec : resolution.specs) {
            allFirstView &= spec.view == 1;
        }
        check(allFirstView, L"default view 1");
        {
            FastOpenGroup views = Group(L"v", L"V");
            views.baseFolder = L"base";
            views.entries = {GlobEntry(L"a.log"), GlobEntry(L"a.log"), GlobEntry(L"*.txt")};
            views.entries[1].view = 2;
            views.entries[2].view = 2;
            const FastOpenResolution resolved = ResolveFastOpenGroup(views, root, now);
            check(resolved.specs.size() == 3 && resolved.specs[0].view == 1 && resolved.specs[1].view == 2 &&
                      resolved.specs[2].view == 2,
                  L"entry views");
            // Dieselbe Datei in beiden Ansichten ist keine Dublette.
            const CollectResult both = CollectFiles(resolved.specs);
            int first = 0;
            int second = 0;
            for (const CollectedFile& file : both.files) {
                (file.view == 2 ? second : first) += 1;
            }
            check(first == 1 && second == 3 && both.duplicates.empty(),
                  L"same file in both views " + std::to_wstring(first) + L"/" + std::to_wstring(second));
        }
        if (resolution.specs.size() == 6) {
            check(resolution.specs[0].kind == OpenSpec::Kind::Path, L"a.log is a path");
            check(resolution.specs[1].kind == OpenSpec::Kind::Glob, L"*.txt is a glob");
            check(resolution.specs[3].kind == OpenSpec::Kind::Regex && !resolution.specs[3].recursive,
                  L"regex spec");
        }

        const CollectResult collected = CollectFiles(resolution.specs);
        const std::wstring b = r + L"base\\";
        std::wstring files;
        for (const CollectedFile& file : collected.files) {
            if (!files.empty()) {
                files += L"|";
            }
            files += file.path.compare(0, b.size(), b) == 0 ? file.path.substr(b.size()) : L"<" + file.path + L">";
        }
        expect(L"collected", files,
               L"a.log|b.txt|c.txt|app_20260305.log|sub\\x_2026.03.log|sub\\deep\\y_2026.03.log|missing.log");

        // Ungueltiger Basisordner: die ganze Gruppe entfaellt.
        group.baseFolder = L"{x:DATE";
        const FastOpenResolution bad = ResolveFastOpenGroup(group, root, now);
        check(bad.specs.empty() && bad.skipped.size() == 1 && bad.skipped[0].entry == -1 &&
                  bad.skipped[0].field == FastOpenSkipped::Field::BaseFolder,
              L"bad base folder");

        // Leerer Basisordner: startDirectory; absoluter Basisordner bleibt.
        group.baseFolder.clear();
        group.entries = {GlobEntry(L"base\\a.log")};
        const FastOpenResolution empty = ResolveFastOpenGroup(group, root, now);
        check(empty.specs.size() == 1 && empty.specs[0].baseDirectory == root, L"empty base folder");
        group.baseFolder = b;
        group.entries = {RegexEntry(L"", L"\\.txt$", false)};
        const FastOpenResolution absolute = ResolveFastOpenGroup(group, L"C:\\elsewhere", now);
        check(absolute.specs.size() == 1 && absolute.specs[0].folder == absolute.specs[0].baseDirectory,
              L"regex folder defaults to base");
        expect(L"regex in base", std::to_wstring(CollectFiles(absolute.specs).files.size()), L"2");

        // Testpfad.
        group.baseFolder = L"C:\\logs";
        group.entries = {GlobEntry(L"app.log"), GlobEntry(L"srv*\\*.log"),
                         RegexEntry(L"sub", L"^a\\d+\\.log$", false), RegexEntry(L"", L"\\.txt$", true),
                         GlobEntry(L"")};
        auto test = [&](int entry, const wchar_t* path) {
            return TestFastOpenEntry(group, entry, path, L"C:\\start", now);
        };
        check(test(0, L"app.log") == FastOpenTestResult::Match, L"test path relative");
        check(test(0, L"C:\\LOGS\\App.log") == FastOpenTestResult::Match, L"test path case");
        check(test(0, L"C:\\logs\\other.log") == FastOpenTestResult::NoMatch, L"test path no match");
        check(test(1, L"C:\\logs\\srv1\\x.log") == FastOpenTestResult::Match, L"test glob");
        check(test(1, L"C:\\logs\\srv1\\x.txt") == FastOpenTestResult::NoMatch, L"test glob no match");
        check(test(2, L"C:\\logs\\sub\\a12.log") == FastOpenTestResult::Match, L"test regex");
        check(test(2, L"C:\\logs\\sub\\b12.log") == FastOpenTestResult::NoMatch, L"test regex no match");
        check(test(2, L"C:\\logs\\sub\\deep\\a12.log") == FastOpenTestResult::InSubfolder, L"test regex subfolder");
        check(test(2, L"C:\\other\\a12.log") == FastOpenTestResult::OutsideFolder, L"test regex outside");
        check(test(3, L"C:\\logs\\x\\y\\z.TXT") == FastOpenTestResult::Match, L"test regex recursive");
        check(test(4, L"C:\\logs\\a.log") == FastOpenTestResult::Invalid, L"test empty entry");
        check(test(9, L"C:\\logs\\a.log") == FastOpenTestResult::Invalid, L"test bad index");

        RemoveTreeFastOpen(root);
    }

    log.push_back(ok ? L"  OK" : L"  FAILED");
    return ok;
}

}  // namespace avtail
