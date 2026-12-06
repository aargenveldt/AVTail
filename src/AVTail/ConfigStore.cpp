#include "ConfigStore.h"

#include "ConfigSetRegistry.h"
#include "FastOpenRegistry.h"
#include "FilterLibraryRegistry.h"
#include "HighlightRulesRegistry.h"
#include "Logging.h"
#include "RecentFilesRegistry.h"
#include "SettingsCatalog.h"
#include "Startup.h"

namespace avtail {

namespace {

class RegistryConfigStore final : public ConfigStore {
public:
    ConfigStoreInfo Info() const override { return ConfigStoreInfo{}; }
    SettingsValues LoadOptions() override { return reg::LoadSettingsValues(); }
    bool SaveOptions(const SettingsValues& values) override { return reg::SaveSettingsValues(values); }
    log::RegistryValues LoadLogging() override { return reg::ReadLoggingRegistry(); }

    std::vector<ConfigSet> LoadConfigSets() override { return reg::LoadConfigSets(); }
    void SaveConfigSets(const std::vector<ConfigSet>& sets) override { reg::SaveConfigSets(sets); }
    void SaveConfigSetRules(const std::wstring& setId, const std::vector<HighlightRuleEntry>& rules) override {
        reg::SaveHighlightRules(reg::ConfigSetRulesKey(setId), rules);
    }
    void SaveConfigSetFavorites(const std::wstring& setId, const std::vector<FilterGroup>& favorites) override {
        reg::SaveFilterFavorites(reg::ConfigSetFavoritesKey(setId), favorites);
    }

    std::vector<FastOpenGroup> LoadFastOpenGroups() override { return reg::LoadFastOpenGroups(); }
    void SaveFastOpenGroups(const std::vector<FastOpenGroup>& groups) override { reg::SaveFastOpenGroups(groups); }

    std::vector<std::wstring> LoadRecentFiles() override { return reg::LoadRecentFiles(); }
    void SaveRecentFiles(const std::vector<std::wstring>& paths) override { reg::SaveRecentFiles(paths); }
    std::vector<FilterGroup> LoadFilterHistory() override { return reg::LoadFilterHistory(); }
    void SaveFilterHistory(const std::vector<FilterGroup>& groups) override { reg::SaveFilterHistory(groups); }
    std::vector<FilterGroup> LoadHighlightHistory() override { return reg::LoadHighlightHistory(); }
    void SaveHighlightHistory(const std::vector<FilterGroup>& groups) override { reg::SaveHighlightHistory(groups); }
    DialogSearchState LoadDialogSearchState() override {
        return DialogSearchState{reg::LoadDialogSearchMode(), reg::LoadDialogHideNonMatches()};
    }
    void SaveDialogSearchState(const DialogSearchState& state) override {
        reg::SaveDialogSearchState(state.mode, state.hideNonMatches);
    }
};

std::unique_ptr<ConfigStore>& ActiveSlot() {
    static std::unique_ptr<ConfigStore> store = CreateRegistryConfigStore();
    return store;
}

ConfigSource g_source = ConfigSource::Registry;
ConfigNotifier g_notifier;

}  // namespace

std::unique_ptr<ConfigStore> CreateRegistryConfigStore() { return std::make_unique<RegistryConfigStore>(); }

ConfigStore& ActiveConfigStore() { return *ActiveSlot(); }

std::unique_ptr<ConfigStore> SetActiveConfigStore(std::unique_ptr<ConfigStore> store, ConfigSource source) {
    std::unique_ptr<ConfigStore> previous = std::move(ActiveSlot());
    ActiveSlot() = std::move(store);
    g_source = source;
    return previous;
}

ConfigSource ActiveConfigSource() { return g_source; }

const wchar_t* ConfigSourceText(ConfigSource source) {
    switch (source) {
        case ConfigSource::Registry: return L"registry";
        case ConfigSource::CommandLine: return L"command line (--config-file)";
        case ConfigSource::ExeFolder: return L"next to the executable";
        case ConfigSource::AppData: return L"user AppData folder";
        case ConfigSource::RegistryPointer: return L"remembered file (registry pointer)";
        case ConfigSource::Menu: return L"chosen in the menu";
    }
    return L"?";
}

void SetConfigNotifier(ConfigNotifier notifier) { g_notifier = std::move(notifier); }

void NotifyConfig(const std::wstring& title, const std::vector<std::wstring>& lines) {
    std::wstring text = title;
    for (const std::wstring& line : lines) {
        text += L" | " + line;
    }
    AVTAIL_LOG_INF(L"Notice: " + text);
    if (g_notifier) {
        g_notifier(title, lines);
    }
}

void UseInFilterHistory(FilterLibrary& library, const FilterGroup& group) {
    library.history.SetCapacity(FilterHistoryCapacity());
    library.history.SetEntries(ActiveConfigStore().LoadFilterHistory());
    library.history.Use(group);
    ActiveConfigStore().SaveFilterHistory(library.history.Entries());
}

void ReplaceInFilterHistory(FilterLibrary& library, const FilterGroup& origin, const FilterGroup& group) {
    library.history.SetCapacity(FilterHistoryCapacity());
    library.history.SetEntries(ActiveConfigStore().LoadFilterHistory());
    library.history.Replace(origin, group);
    ActiveConfigStore().SaveFilterHistory(library.history.Entries());
}

void UseInHighlightHistory(FilterLibrary& library, const FilterGroup& group) {
    library.history.SetCapacity(HighlightHistoryCapacity());
    library.history.SetEntries(ActiveConfigStore().LoadHighlightHistory());
    library.history.Use(group);
    ActiveConfigStore().SaveHighlightHistory(library.history.Entries());
}

bool AddToFilterFavorites(FilterLibrary& library, const std::wstring& setId, FilterGroup group) {
    if (group.id.empty()) {
        group.id = NewFilterGroupId();
    }
    // library.favorites sind die (aufgeloesten) Favoriten des Satzes - frisch
    // gelesen fehlte Referenzen der Inhalt fuer den Dublettenvergleich.
    if (!AddFavorite(library.favorites, group)) {
        return false;
    }
    ActiveConfigStore().SaveConfigSetFavorites(setId, library.favorites);
    return true;
}

}  // namespace avtail
