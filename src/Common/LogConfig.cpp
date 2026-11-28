#include "LogConfig.h"

#include <windows.h>

#include "LogOptions.h"

namespace avtail::log {

namespace {

std::wstring Expand(const std::wstring& text) {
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

std::wstring Trimmed(const std::wstring& text) {
    const std::size_t first = text.find_first_not_of(L" \t");
    if (first == std::wstring::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(L" \t");
    return text.substr(first, last - first + 1);
}

bool EqualIgnoreCase(const std::wstring& a, const wchar_t* b) {
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b, -1, TRUE) == CSTR_EQUAL;
}

}  // namespace

std::wstring DefaultLogPath() {
    return Expand(L"%LOCALAPPDATA%\\Aargenveldt\\AVTail\\AVTail.log");
}

std::wstring ResolveLogPath(const std::wstring& path) {
    const std::wstring expanded = Expand(path);
    const DWORD needed = GetFullPathNameW(expanded.c_str(), 0, nullptr, nullptr);
    if (needed == 0) {
        return expanded;
    }
    std::wstring full(needed, L'\0');
    const DWORD written = GetFullPathNameW(expanded.c_str(), needed, full.data(), nullptr);
    if (written == 0 || written >= needed) {
        return expanded;
    }
    full.resize(written);
    return full;
}

Config ResolveConfig(const CommandLineOptions& commandLine, const RegistryValues& registry) {
    Config config;
    auto warn = [&](const std::wstring& text) { config.warnings.push_back(text); };

    // Eingeschaltet?
    bool registryEnabled = false;
    if (registry.enabledInvalid) {
        warn(L"Registry value Logging\\Enabled has the wrong type (REG_DWORD expected)");
    } else if (registry.enabled) {
        registryEnabled = *registry.enabled != 0;
    }
    if (commandLine.noLog) {
        config.enabled = false;
    } else if (commandLine.logRequested) {
        config.enabled = true;
        config.source = ActivationSource::CommandLine;
    } else if (registryEnabled) {
        config.enabled = true;
        config.source = ActivationSource::Registry;
    }

    // Level.
    if (commandLine.logLevel) {
        config.options.minLevel = *commandLine.logLevel;
    } else if (registry.levelInvalid) {
        warn(L"Registry value Logging\\Level has the wrong type (REG_SZ expected), using default " +
             std::wstring(LevelName(kDefaultLevel)));
        config.options.minLevel = kDefaultLevel;
    } else if (registry.level && !Trimmed(*registry.level).empty()) {
        const std::optional<Level> level = ParseLevel(*registry.level);
        if (level) {
            config.options.minLevel = *level;
        } else {
            warn(L"Registry value Logging\\Level is invalid (\"" + *registry.level + L"\"), using default " +
                 LevelName(kDefaultLevel));
            config.options.minLevel = kDefaultLevel;
        }
    } else {
        config.options.minLevel = kDefaultLevel;
    }

    // Datei.
    std::wstring path;
    if (commandLine.logFile) {
        path = *commandLine.logFile;
    } else if (registry.fileInvalid) {
        warn(L"Registry value Logging\\File has the wrong type (REG_SZ/REG_EXPAND_SZ expected), using the default path");
    } else if (registry.file) {
        path = Trimmed(*registry.file);
    }
    config.options.path = path.empty() ? DefaultLogPath() : ResolveLogPath(path);

    // Generationen.
    if (commandLine.logGenerations) {
        config.options.generations = *commandLine.logGenerations;
    } else if (registry.generationsInvalid) {
        warn(L"Registry value Logging\\Generations has the wrong type (REG_DWORD expected), using default " +
             std::to_wstring(kDefaultGenerations));
        config.options.generations = kDefaultGenerations;
    } else if (registry.generations) {
        config.options.generations = ClampGenerations(*registry.generations);
    } else {
        config.options.generations = kDefaultGenerations;
    }

    // Maximale Groesse.
    if (commandLine.logMaxSize) {
        config.options.maxSizeBytes = *commandLine.logMaxSize;
    } else if (registry.maxSizeInvalid) {
        warn(L"Registry value Logging\\MaxSize has the wrong type (REG_SZ expected), using default 10MB");
        config.options.maxSizeBytes = kDefaultMaxSizeBytes;
    } else if (registry.maxSize && !Trimmed(*registry.maxSize).empty()) {
        const std::optional<std::uint64_t> size = ParseByteSize(*registry.maxSize);
        if (size) {
            config.options.maxSizeBytes = *size;
        } else {
            warn(L"Registry value Logging\\MaxSize is invalid (\"" + *registry.maxSize + L"\"), using default 10MB");
            config.options.maxSizeBytes = kDefaultMaxSizeBytes;
        }
    } else {
        config.options.maxSizeBytes = kDefaultMaxSizeBytes;
    }

    // Ueberschreiben.
    if (commandLine.logOverwrite) {
        config.options.overwrite = true;
    } else if (registry.overwriteInvalid) {
        warn(L"Registry value Logging\\Overwrite has the wrong type (REG_DWORD expected), using default 0");
    } else if (registry.overwrite) {
        config.options.overwrite = *registry.overwrite != 0;
    }

    // Hinweis bei nicht oeffenbarer Logdatei.
    if (registry.openErrorNoticeInvalid) {
        warn(L"Registry value Logging\\OpenErrorNotice has the wrong type (REG_SZ expected), using default Dialog");
    } else if (registry.openErrorNotice && !Trimmed(*registry.openErrorNotice).empty()) {
        const std::wstring notice = Trimmed(*registry.openErrorNotice);
        if (EqualIgnoreCase(notice, L"Toast")) {
            config.openErrorNotice = NoticeStyle::Toast;
        } else if (!EqualIgnoreCase(notice, L"Dialog")) {
            warn(L"Registry value Logging\\OpenErrorNotice is invalid (\"" + notice + L"\"), using default Dialog");
        }
    }

    return config;
}

}  // namespace avtail::log
