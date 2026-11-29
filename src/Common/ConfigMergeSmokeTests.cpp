// Smoke-Tests des Zusammenfuehrens je Wert ([15] Phase 3).
#include <string>
#include <vector>

#include "ConfigMerge.h"
#include "SmokeTests.h"

namespace avtail {

namespace {

bool Expect(std::vector<std::wstring>& log, const wchar_t* what, bool condition) {
    if (!condition) {
        log.push_back(std::wstring(L"  FAIL ") + what);
    }
    return condition;
}

ConfigSet Set(const wchar_t* id, const wchar_t* name, const wchar_t* description = L"") {
    ConfigSet set;
    set.id = id;
    set.name = name;
    set.description = description;
    return set;
}

FastOpenGroup Group(const wchar_t* id, const wchar_t* name) {
    FastOpenGroup group;
    group.id = id;
    group.name = name;
    return group;
}

template <typename T>
std::wstring Ids(const std::vector<T>& items) {
    std::wstring text;
    for (const T& item : items) {
        text += item.id + L";";
    }
    return text;
}

}  // namespace

bool RunConfigMergeSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[ConfigMerge]");
    bool ok = true;

    // --- Optionen je Schluessel ---
    {
        const SettingsValues base = {{L"FontSize", L"9"}, {L"TabWidth", L"4"}, {L"WordWrap", L"0"}};
        SettingsValues mine = base;
        mine[L"FontSize"] = L"11";  // hier geaendert.
        SettingsValues theirs = base;
        theirs[L"TabWidth"] = L"8";  // dort geaendert.
        theirs[L"NewKey"] = L"x";    // dort hinzugefuegt.
        std::vector<std::wstring> conflicts;
        SettingsValues merged = merge::MergeOptions(base, mine, theirs, conflicts);
        ok &= Expect(log, L"options: own change kept", merged[L"FontSize"] == L"11");
        ok &= Expect(log, L"options: their change kept", merged[L"TabWidth"] == L"8");
        ok &= Expect(log, L"options: their new key kept", merged[L"NewKey"] == L"x");
        ok &= Expect(log, L"options: no conflict", conflicts.empty());

        theirs[L"FontSize"] = L"10";  // beide geaendert.
        mine.erase(L"WordWrap");      // hier auf den Standard zurueck.
        merged = merge::MergeOptions(base, mine, theirs, conflicts);
        ok &= Expect(log, L"options: conflict - own value wins", merged[L"FontSize"] == L"11");
        ok &= Expect(log, L"options: conflict reported", conflicts.size() == 1);
        ok &= Expect(log, L"options: own removal applied", merged.find(L"WordWrap") == merged.end());

        conflicts.clear();
        merged = merge::MergeOptions(base, base, theirs, conflicts);
        ok &= Expect(log, L"options: nothing changed here = theirs", merged == theirs && conflicts.empty());
    }

    // --- Konfigurationssaetze je Satz ---
    {
        const std::vector<ConfigSet> base = {MakeDefaultConfigSet(), Set(L"a", L"A"), Set(L"b", L"B"),
                                             Set(L"c", L"C")};
        // Hier: A geaendert, C geloescht, D neu, Reihenfolge B vor A.
        std::vector<ConfigSet> mine = {MakeDefaultConfigSet(), Set(L"b", L"B"), Set(L"a", L"A", L"mine"),
                                       Set(L"d", L"D")};
        // Dort: B geaendert, E neu hinter B.
        std::vector<ConfigSet> theirs = {MakeDefaultConfigSet(), Set(L"a", L"A"), Set(L"b", L"B", L"theirs"),
                                         Set(L"e", L"E"), Set(L"c", L"C")};
        std::vector<std::wstring> conflicts;
        std::vector<ConfigSet> merged = merge::MergeConfigSets(base, mine, theirs, conflicts);
        ok &= Expect(log, L"sets: order and membership", Ids(merged) == L"[default];b;e;a;d;");
        const auto find = [&merged](const wchar_t* id) -> const ConfigSet* {
            for (const ConfigSet& set : merged) {
                if (set.id == id) {
                    return &set;
                }
            }
            return nullptr;
        };
        ok &= Expect(log, L"sets: their change kept", find(L"b") && find(L"b")->description == L"theirs");
        ok &= Expect(log, L"sets: own change kept", find(L"a") && find(L"a")->description == L"mine");
        ok &= Expect(log, L"sets: no conflict", conflicts.empty());

        // Dort geloescht, hier unveraendert -> geloescht; hier geloescht,
        // dort geaendert -> geloescht mit Konflikt.
        mine = {MakeDefaultConfigSet(), Set(L"a", L"A"), Set(L"b", L"B")};
        theirs = {MakeDefaultConfigSet(), Set(L"b", L"B"), Set(L"c", L"C", L"theirs")};
        merged = merge::MergeConfigSets(base, mine, theirs, conflicts);
        ok &= Expect(log, L"sets: deletions on both sides", Ids(merged) == L"[default];b;");
        ok &= Expect(log, L"sets: deleted-but-changed reported", conflicts.size() == 1);

        // [default] fehlt nie und steht vorn.
        conflicts.clear();
        merged = merge::MergeConfigSets({}, {Set(L"x", L"X")}, {}, conflicts);
        ok &= Expect(log, L"sets: [default] first", Ids(merged) == L"[default];x;");
    }

    // --- Fast-Open-Gruppen ---
    {
        const std::vector<FastOpenGroup> base = {Group(L"g1", L"One")};
        const std::vector<FastOpenGroup> mine = {Group(L"g1", L"One"), Group(L"g2", L"Two")};
        const std::vector<FastOpenGroup> theirs = {Group(L"g3", L"Three"), Group(L"g1", L"One")};
        std::vector<std::wstring> conflicts;
        const std::vector<FastOpenGroup> merged = merge::MergeFastOpenGroups(base, mine, theirs, conflicts);
        ok &= Expect(log, L"groups: both additions kept", Ids(merged) == L"g3;g1;g2;");
    }

    if (ok) {
        log.push_back(L"  OK");
    }
    return ok;
}

}  // namespace avtail
