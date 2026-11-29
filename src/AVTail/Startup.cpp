#include "Startup.h"

#include <shellapi.h>

#include <thread>

#include "AVTailVersion.h"
#include "LogOptions.h"
#include "LogText.h"
#include "ConfigStore.h"
#include "Logging.h"
#include "RegistryValues.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kLoggingKey[] = AVTAIL_REGISTRY_ROOT L"\\Logging";

#ifdef _WIN64
constexpr wchar_t kPlatform[] = L"x64";
#else
constexpr wchar_t kPlatform[] = L"x86";
#endif

// Wert lesen samt Typpruefung: nullopt = fehlt; invalid = falscher Typ.
template <typename T>
void ReadValue(HKEY key, const wchar_t* name, std::optional<T>& value, bool& invalid);

template <>
void ReadValue<DWORD>(HKEY key, const wchar_t* name, std::optional<DWORD>& value, bool& invalid) {
    DWORD type = 0;
    DWORD data = 0;
    DWORD bytes = sizeof(data);
    const LSTATUS status = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&data), &bytes);
    if (status == ERROR_FILE_NOT_FOUND) {
        return;
    }
    if (status != ERROR_SUCCESS || type != REG_DWORD) {
        invalid = true;
        return;
    }
    value = data;
}

template <>
void ReadValue<std::wstring>(HKEY key, const wchar_t* name, std::optional<std::wstring>& value, bool& invalid) {
    DWORD type = 0;
    DWORD bytes = 0;
    LSTATUS status = RegQueryValueExW(key, name, nullptr, &type, nullptr, &bytes);
    if (status == ERROR_FILE_NOT_FOUND) {
        return;
    }
    if (status != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) {
        invalid = true;
        return;
    }
    std::wstring text(bytes / sizeof(wchar_t) + 1, L'\0');
    bytes = static_cast<DWORD>(text.size() * sizeof(wchar_t));
    status = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(text.data()), &bytes);
    if (status != ERROR_SUCCESS) {
        invalid = true;
        return;
    }
    text.resize(wcsnlen(text.c_str(), text.size()));  // Nicht garantiert nullterminiert.
    value = text;
}

std::wstring SystemErrorText(DWORD error) {
    wchar_t* buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error,
        0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring text = length > 0 ? std::wstring(buffer, length) : std::wstring();
    if (buffer) {
        LocalFree(buffer);
    }
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r' || text.back() == L' ')) {
        text.pop_back();
    }
    return text + L" (" + std::to_wstring(error) + L")";
}

const wchar_t* SourceText(log::ActivationSource source) {
    switch (source) {
        case log::ActivationSource::CommandLine: return L"command line";
        case log::ActivationSource::Registry: return L"registry";
        case log::ActivationSource::None: break;
    }
    return L"-";
}

// Windows-Version ohne Kompatibilitaets-Shim (GetVersionEx luegt ohne
// Manifest-Eintrag): RtlGetVersion aus ntdll.
std::wstring WindowsVersionText() {
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW info{};
    info.dwOSVersionInfoSize = sizeof(info);
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto rtlGetVersion =
        ntdll ? reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")))
              : nullptr;
    if (!rtlGetVersion || rtlGetVersion(&info) != 0) {
        return L"unknown";
    }
    std::wstring text = std::to_wstring(info.dwMajorVersion) + L"." + std::to_wstring(info.dwMinorVersion) + L"." +
                        std::to_wstring(info.dwBuildNumber);
    if (info.szCSDVersion[0] != L'\0') {
        text += L" " + std::wstring(info.szCSDVersion);
    }
    BOOL wow64 = FALSE;
    if (IsWow64Process(GetCurrentProcess(), &wow64) && wow64) {
        text += L" (WOW64)";
    }
    return text;
}

std::wstring LanguageName(LANGID language) {
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    if (LCIDToLocaleName(MAKELCID(language, SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0) == 0) {
        return std::to_wstring(language);
    }
    return name;
}

std::wstring ModulePath() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length < path.size()) {
            path.resize(length);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

std::wstring CurrentDirectory() {
    std::wstring path(GetCurrentDirectoryW(0, nullptr), L'\0');
    path.resize(GetCurrentDirectoryW(static_cast<DWORD>(path.size()), path.data()));
    return path;
}

void WriteEnvironment() {
    log::WriteAlways(__FUNCTION__, L"Windows " + WindowsVersionText() + L", executable " + ModulePath());
    HDC screen = GetDC(nullptr);
    const int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 0;
    if (screen) {
        ReleaseDC(nullptr, screen);
    }
    log::WriteAlways(__FUNCTION__, L"UI language " + LanguageName(GetUserDefaultUILanguage()) + L", locale " +
                                       LanguageName(LANGIDFROMLCID(GetUserDefaultLCID())) + L", ANSI code page " +
                                       std::to_wstring(GetACP()) + L", OEM code page " + std::to_wstring(GetOEMCP()) +
                                       L", system DPI " + std::to_wstring(dpi) + L", monitors " +
                                       std::to_wstring(GetSystemMetrics(SM_CMONITORS)));
    log::WriteAlways(__FUNCTION__, L"Current directory " + CurrentDirectory());
}

UINT ProblemStringId(CommandLineProblem::Kind kind) {
    switch (kind) {
        case CommandLineProblem::Kind::MissingValue: return IDS_CMD_MISSING_VALUE;
        case CommandLineProblem::Kind::UnexpectedValue: return IDS_CMD_UNEXPECTED_VALUE;
        case CommandLineProblem::Kind::InvalidLevel: return IDS_CMD_INVALID_LEVEL;
        case CommandLineProblem::Kind::InvalidGenerations: return IDS_CMD_INVALID_GENERATIONS;
        case CommandLineProblem::Kind::InvalidSize: return IDS_CMD_INVALID_SIZE;
        case CommandLineProblem::Kind::InvalidView: return IDS_CMD_INVALID_VIEW;
    }
    return IDS_CMD_MISSING_VALUE;
}

}  // namespace

std::vector<std::wstring> GetCommandLineArguments() {
    std::vector<std::wstring> args;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        return args;
    }
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    LocalFree(argv);
    return args;
}

log::RegistryValues reg::ReadLoggingRegistry() {
    log::RegistryValues values;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kLoggingKey, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return values;
    }
    ReadValue(key, L"Enabled", values.enabled, values.enabledInvalid);
    ReadValue(key, L"Level", values.level, values.levelInvalid);
    ReadValue(key, L"File", values.file, values.fileInvalid);
    ReadValue(key, L"Generations", values.generations, values.generationsInvalid);
    ReadValue(key, L"MaxSize", values.maxSize, values.maxSizeInvalid);
    ReadValue(key, L"Overwrite", values.overwrite, values.overwriteInvalid);
    ReadValue(key, L"OpenErrorNotice", values.openErrorNotice, values.openErrorNoticeInvalid);
    RegCloseKey(key);
    return values;
}

LoggingStart StartDiagnosticLogging(const CommandLineOptions& commandLine) {
    const log::Config config = log::ResolveConfig(commandLine, ActiveConfigStore().LoadLogging());
    LoggingStart start;
    start.noticeStyle = config.openErrorNotice;
    if (!config.enabled) {
        log::EndStartupBuffer(false);
        return start;
    }

    const log::InitializeResult result = log::Initialize(config.options);
    if (!result.ok) {
        log::EndStartupBuffer(false);
        start.openFailure = LoggingStart::OpenFailure{config.options.path, SystemErrorText(result.error)};
        return start;
    }

    const log::Options& options = config.options;
    start.logPath = options.path;
    log::WriteAlways(__FUNCTION__, L"AVTail " AVTAIL_VERSION_WSTRING L" (" + std::wstring(kPlatform) + L"), PID " +
                                       std::to_wstring(GetCurrentProcessId()) + L", logging enabled via " +
                                       SourceText(config.source));
    log::WriteAlways(__FUNCTION__, L"Log level " + std::wstring(log::LevelName(options.minLevel)) + L", file " +
                                       options.path + L", max size " + log::Bytes(options.maxSizeBytes) + L", " +
                                       std::to_wstring(options.generations) + L" generation(s), overwrite " +
                                       log::OnOff(options.overwrite));
    if (result.overwriteSkipped) {
        log::WriteAlways(__FUNCTION__, L"Overwrite skipped: another instance is writing to the file");
    }
    log::WriteAlways(__FUNCTION__, L"Command line: " + std::wstring(GetCommandLineW()));
    WriteEnvironment();
    // Was vor dem Start des Logs anfiel (Auswahl der Konfigurationsdatei).
    log::EndStartupBuffer(true);
    for (const std::wstring& warning : config.warnings) {
        AVTAIL_LOG_WRN(warning);
    }
    for (const std::wstring& unknown : commandLine.unknown) {
        AVTAIL_LOG_WRN(L"Unknown command-line parameter: " + unknown);
    }
    for (const CommandLineProblem& problem : commandLine.problems) {
        AVTAIL_LOG_WRN(L"Invalid command-line value: " + problem.argument);
    }
    if (commandLine.noGlob) {
        AVTAIL_LOG_INF(L"Wildcard expansion disabled (--no-glob)");
    }
    for (const OpenItem& item : commandLine.items) {
        AVTAIL_LOG_DBG(std::wstring(item.kind == OpenItem::Kind::FastOpen ? L"Fast Open group from command line: "
                                                                           : L"File argument: ") +
                       log::Quote(item.value));
    }
    return start;
}

std::wstring CommandLineMessage(const CommandLineOptions& commandLine) {
    std::wstring text;
    if (!commandLine.unknown.empty()) {
        text += LoadStr(IDS_CMD_UNKNOWN);
        for (const std::wstring& unknown : commandLine.unknown) {
            text += L"\n    " + unknown;
        }
        text += L"\n\n";
    }
    for (const CommandLineProblem& problem : commandLine.problems) {
        text += FormatStr(ProblemStringId(problem.kind), problem.argument) + L"\n";
    }
    if (text.empty()) {
        return text;
    }
    if (!commandLine.problems.empty()) {
        text += L"\n";
    }
    text += LoadStr(IDS_CMD_VALID_PARAMETERS);
    return text;
}

void ShowCommandLineHelp() {
    MessageBoxW(nullptr, LoadStr(IDS_CMD_HELP).c_str(), LoadStr(IDS_APP_NAME).c_str(), MB_OK | MB_ICONINFORMATION);
}

void ShowLogOpenFailureDialog(const LoggingStart::OpenFailure& failure) {
    static bool shown = false;
    if (shown) {
        return;
    }
    shown = true;
    // Eine Meldung im eigenen Thread ist gegenueber dem Hauptfenster
    // nicht-modal; MB_TOPMOST haelt sie im Vordergrund. Beim Programmende
    // verschwindet sie mit dem Prozess.
    const std::wstring message = FormatStr(IDS_LOG_OPEN_FAILED, failure.path + L"\n\n" + failure.reason);
    const std::wstring caption = LoadStr(IDS_APP_NAME);
    std::thread([message, caption]() {
        MessageBoxW(nullptr, message.c_str(), caption.c_str(), MB_OK | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
    }).detach();
}

}  // namespace avtail
