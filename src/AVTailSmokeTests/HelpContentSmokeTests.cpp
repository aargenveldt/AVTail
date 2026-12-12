// Smoke test fuer [23] Hilfe und Cheat-Sheets: die Hilfeinhalte unter
// docs/help/en (wie beim Build zusammengefuegt) sind fehlerfrei, und die
// Kontexthilfe ist vollstaendig - jede Befehls-ID aus den Menues von
// AVTail.rc, jeder Toolbar-Eintrag, jede Fensterklasse und jedes direkt
// gesetzte Thema (HelpContextTable.h) zeigt auf ein existierendes Thema.
#include <windows.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "HelpContextTable.h"
#include "HelpDocument.h"
#include "SmokeTests.h"

#ifndef AVTAIL_SOURCE_DIR
#error AVTAIL_SOURCE_DIR must name the source tree
#endif

namespace avtail {

namespace {

std::wstring Widen(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

bool ReadFileText(const std::wstring& path, std::string& text) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    text = buffer.str();
    return true;
}

// Die *.md eines Ordners (ohne Unterordner), sortiert.
std::vector<std::wstring> MarkdownFiles(const std::wstring& directory) {
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((directory + L"\\*.md").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        return names;
    }
    do {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            names.push_back(data.cFileName);
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    std::sort(names.begin(), names.end());
    return names;
}

std::wstring SourceRoot() { return Widen(AVTAIL_SOURCE_DIR); }

// Die Hilfe wie im Build: obere Dateien, danach cheatsheets/.
bool LoadHelp(std::vector<help::SourceFile>& files) {
    const std::wstring base = SourceRoot() + L"\\docs\\help\\en";
    for (const std::wstring& name : MarkdownFiles(base)) {
        std::string text;
        if (!ReadFileText(base + L"\\" + name, text)) {
            return false;
        }
        files.push_back(help::SourceFile{name, Widen(text)});
    }
    for (const std::wstring& name : MarkdownFiles(base + L"\\cheatsheets")) {
        std::string text;
        if (!ReadFileText(base + L"\\cheatsheets\\" + name, text)) {
            return false;
        }
        files.push_back(help::SourceFile{L"cheatsheets/" + name, Widen(text)});
    }
    for (help::SourceFile& file : files) {
        std::wstring normalized;
        for (wchar_t c : file.text) {
            if (c != L'\r') {
                normalized += c;
            }
        }
        file.text = normalized;
    }
    return !files.empty();
}

// "#define NAME value" aus resource.h.
std::map<std::string, int> ResourceIds() {
    std::map<std::string, int> ids;
    std::string text;
    ReadFileText(SourceRoot() + L"\\src\\AVTail\\resources\\resource.h", text);
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream words(line);
        std::string define, name, value;
        if (words >> define >> name >> value && define == "#define") {
            char* end = nullptr;
            const long number = std::strtol(value.c_str(), &end, 0);
            if (end && *end == '\0') {
                ids[name] = static_cast<int>(number);
            }
        }
    }
    return ids;
}

// Die Befehls-IDs der MENUITEM-Zeilen in AVTail.rc (ohne SEPARATOR).
std::vector<std::string> MenuCommands() {
    std::vector<std::string> names;
    std::string text;
    ReadFileText(SourceRoot() + L"\\src\\AVTail\\resources\\AVTail.rc", text);
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const std::size_t item = line.find("MENUITEM");
        if (item == std::string::npos || line.find("SEPARATOR") != std::string::npos) {
            continue;
        }
        // MENUITEM "Text", ID_XXX[, Flags]
        const std::size_t quoteEnd = line.rfind('"');
        if (quoteEnd == std::string::npos) {
            continue;
        }
        const std::size_t comma = line.find(',', quoteEnd);
        if (comma == std::string::npos) {
            continue;
        }
        std::size_t start = line.find_first_not_of(" \t", comma + 1);
        std::size_t end = line.find_first_of(" \t,\r", start);
        if (start != std::string::npos) {
            names.push_back(line.substr(start, end == std::string::npos ? std::string::npos : end - start));
        }
    }
    return names;
}

}  // namespace

bool RunHelpContentSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[HelpContent]");
    bool ok = true;
    auto fail = [&log, &ok](const std::wstring& what) {
        log.push_back(L"  FAIL " + what);
        ok = false;
    };

    std::vector<help::SourceFile> files;
    if (!LoadHelp(files)) {
        fail(L"docs/help/en could not be read");
        log.push_back(L"  FAILED");
        return false;
    }
    const std::wstring joined = help::ExpandGenerated(help::JoinSources(files), [](const std::wstring& name) {
        return name == L"command-line" ? std::wstring(L"```\nAVTail.exe [options] [files]\n```\n") : std::wstring();
    });
    const help::Document doc = help::Parse(joined);
    for (const std::wstring& problem : doc.problems) {
        fail(L"parse: " + problem);
    }
    for (const std::wstring& problem : help::Validate(doc, &help::IsKnownPicture)) {
        fail(L"content: " + problem);
    }

    auto requireTopic = [&doc, &fail](const std::wstring& topic, const std::wstring& user) {
        if (doc.Find(topic) < 0) {
            fail(L"missing topic \"" + topic + L"\" (" + user + L")");
        }
    };

    // Befehle aus den Menues.
    const std::map<std::string, int> ids = ResourceIds();
    const std::vector<std::string> commands = MenuCommands();
    if (commands.size() < 50) {
        fail(L"AVTail.rc: only " + std::to_wstring(commands.size()) + L" menu items found");
    }
    for (const std::string& name : commands) {
        const auto id = ids.find(name);
        if (id == ids.end()) {
            fail(L"resource.h: no value for " + Widen(name));
            continue;
        }
        bool covered = false;
        for (const help::CommandTopic& entry : help::kCommandTopics) {
            if (id->second >= entry.first && id->second <= entry.last) {
                covered = true;
                break;
            }
        }
        if (!covered) {
            fail(L"no help topic for menu command " + Widen(name));
        }
    }
    for (const help::CommandTopic& entry : help::kCommandTopics) {
        requireTopic(entry.topic, L"command " + std::to_wstring(entry.first));
    }
    for (const wchar_t* topic : help::kMenuBarTopics) {
        requireTopic(topic, L"menu bar");
    }
    for (const help::ClassTopic& entry : help::kClassTopics) {
        requireTopic(entry.topic, std::wstring(L"class ") + entry.className);
    }
    for (const wchar_t* topic : help::kDirectTopics) {
        requireTopic(topic, L"SetHelpTopic");
    }
    // Toolbar.
    for (ToolbarItem item : AllToolbarItems()) {
        const auto entry = std::find_if(std::begin(help::kToolbarTopics), std::end(help::kToolbarTopics),
                                        [item](const help::ToolbarTopic& t) { return t.item == item; });
        if (entry == std::end(help::kToolbarTopics)) {
            fail(std::wstring(L"no help topic for toolbar item ") + ToolbarItemName(item));
        } else {
            requireTopic(entry->topic, std::wstring(L"toolbar ") + ToolbarItemName(item));
        }
    }
    // Cheat-Sheets: die sechs aus [23].
    const wchar_t* sheets[] = {L"cheat.command-line", L"cheat.keyboard",       L"cheat.regex",
                               L"cheat.globbing",     L"cheat.filter-symbols", L"cheat.scoped-groups"};
    const std::vector<int> found = doc.CheatSheets();
    for (const wchar_t* sheet : sheets) {
        const int topic = doc.Find(sheet);
        if (topic < 0 || std::find(found.begin(), found.end(), topic) == found.end()) {
            fail(std::wstring(L"cheat sheet missing: ") + sheet + L" (topic " + std::to_wstring(topic) +
                 (topic >= 0 ? L", file " + doc.topics[static_cast<std::size_t>(topic)].file + L", parent " +
                                   std::to_wstring(doc.topics[static_cast<std::size_t>(topic)].parent)
                             : std::wstring()) +
                 L")");
        }
    }
    log.push_back(L"  " + std::to_wstring(doc.topics.size()) + L" topics, " + std::to_wstring(found.size()) +
                  L" cheat sheets, " + std::to_wstring(commands.size()) + L" menu commands checked");
    log.push_back(ok ? L"  OK" : L"  FAILED");
    return ok;
}

}  // namespace avtail
