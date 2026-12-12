#include "Startup.h"

#include <shellapi.h>

#include <algorithm>
#include <string>
#include <thread>

#include "AVTailVersion.h"
#include "LogOptions.h"
#include "LogText.h"
#include "ConfigStore.h"
#include "Logging.h"
#include "RegistryValues.h"
#include "ShellActions.h"
#include "Strings.h"
#include "ContextHelp.h"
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

namespace {

// Hilfetext mit CRLF - fuer Datei, Pipe, Konsole und das Eingabefeld.
std::wstring CommandLineHelpText() {
    const std::wstring raw = LoadStr(IDS_CMD_HELP);
    std::wstring text;
    text.reserve(raw.size() + raw.size() / 20);
    for (const wchar_t c : raw) {
        if (c == L'\n') {
            text += L"\r\n";
        } else {
            text += c;
        }
    }
    return text + L"\r\n";
}

bool WriteAll(HANDLE handle, const void* data, DWORD bytes) {
    const auto* cursor = static_cast<const char*>(data);
    while (bytes > 0) {
        DWORD written = 0;
        if (!WriteFile(handle, cursor, bytes, &written, nullptr) || written == 0) {
            return false;
        }
        cursor += written;
        bytes -= written;
    }
    return true;
}

struct HelpPanelState {
    std::wstring title;  // leer: Titel der Vorlage.
    std::wstring text;
    HFONT font = nullptr;
    SIZE minimum{};  // kleinste Fenstergroesse (die der Vorlage).
};

// Feld fuellt das Fenster, die Buttons unten rechts.
void LayoutHelpPanel(HWND dialog) {
    RECT client{};
    GetClientRect(dialog, &client);
    RECT unit{0, 0, 7, 14};  // Rand 7 DLU, Buttonhoehe 14 DLU.
    MapDialogRect(dialog, &unit);
    const int margin = unit.right;
    const int buttonHeight = unit.bottom;
    RECT buttonRect{0, 0, 50, 4};  // Buttonbreite 50, Abstand 4 DLU.
    MapDialogRect(dialog, &buttonRect);
    const int buttonWidth = buttonRect.right;
    const int gap = buttonRect.bottom;
    const int buttonTop = client.bottom - margin - buttonHeight;
    HDWP defer = BeginDeferWindowPos(3);
    defer = DeferWindowPos(defer, GetDlgItem(dialog, IDC_CMD_HELP_TEXT), nullptr, margin, margin,
                           std::max(0, static_cast<int>(client.right - 2 * margin)),
                           std::max(0, buttonTop - gap - margin), SWP_NOZORDER | SWP_NOACTIVATE);
    defer = DeferWindowPos(defer, GetDlgItem(dialog, IDCANCEL), nullptr, client.right - margin - buttonWidth,
                           buttonTop, buttonWidth, buttonHeight, SWP_NOZORDER | SWP_NOACTIVATE);
    defer = DeferWindowPos(defer, GetDlgItem(dialog, IDC_CMD_HELP_COPY), nullptr,
                           client.right - margin - 2 * buttonWidth - gap, buttonTop, buttonWidth, buttonHeight,
                           SWP_NOZORDER | SWP_NOACTIVATE);
    EndDeferWindowPos(defer);
}

void InitHelpPanel(HWND dialog, HelpPanelState& state) {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    SendMessageW(dialog, WM_SETICON, ICON_BIG,
                 reinterpret_cast<LPARAM>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                     GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0)));
    SendMessageW(dialog, WM_SETICON, ICON_SMALL,
                 reinterpret_cast<LPARAM>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                     GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                                     0)));
    RECT window{};
    GetWindowRect(dialog, &window);
    state.minimum = SIZE{window.right - window.left, window.bottom - window.top};
    if (!state.title.empty()) {
        SetWindowTextW(dialog, state.title.c_str());
    }

    // Festbreitenschrift in der Groesse der Dialogschrift.
    LOGFONTW logFont{};
    GetObjectW(reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0)), sizeof(logFont), &logFont);
    wcscpy_s(logFont.lfFaceName, L"Consolas");
    logFont.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
    logFont.lfCharSet = DEFAULT_CHARSET;
    state.font = CreateFontIndirectW(&logFont);
    HWND edit = GetDlgItem(dialog, IDC_CMD_HELP_TEXT);
    SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), FALSE);
    SetWindowTextW(edit, state.text.c_str());

    // So gross, dass der Text ohne Rollen passt - hoechstens der
    // Arbeitsbereich des Monitors.
    HDC dc = GetDC(edit);
    HGDIOBJ old = SelectObject(dc, state.font);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    int widest = 0;
    int lines = 0;
    std::size_t start = 0;
    while (start < state.text.size()) {
        std::size_t end = state.text.find(L"\r\n", start);
        if (end == std::wstring::npos) {
            end = state.text.size();
        }
        SIZE extent{};
        GetTextExtentPoint32W(dc, state.text.c_str() + start, static_cast<int>(end - start), &extent);
        widest = std::max(widest, static_cast<int>(extent.cx));
        ++lines;
        start = end + 2;
    }
    SelectObject(dc, old);
    ReleaseDC(edit, dc);
    RECT editRect{};
    GetWindowRect(edit, &editRect);
    RECT client{};
    GetClientRect(edit, &client);
    const int extraX = (window.right - window.left) - client.right + 2 * metrics.tmAveCharWidth;
    const int extraY = (window.bottom - window.top) - client.bottom + metrics.tmHeight;
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(dialog, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& work = monitor.rcWork;
    const int width = std::clamp(static_cast<int>(widest + extraX), static_cast<int>(state.minimum.cx),
                                 static_cast<int>(work.right - work.left));
    const int height = std::clamp(static_cast<int>(lines * metrics.tmHeight + extraY),
                                  static_cast<int>(state.minimum.cy), static_cast<int>(work.bottom - work.top));
    SetWindowPos(dialog, nullptr, work.left + (work.right - work.left - width) / 2,
                 work.top + (work.bottom - work.top - height) / 2, width, height, SWP_NOZORDER);
    LayoutHelpPanel(dialog);
    // Kein vorausgewaehlter Text im Feld; der Fokus auf "Close".
    SetFocus(GetDlgItem(dialog, IDCANCEL));
}

INT_PTR CALLBACK HelpPanelProc(HWND dialog, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<HelpPanelState*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG:
            SetHelpTopic(dialog, L"about");  // [23] Lizenzen bzw. --help-panel
            SetWindowLongPtrW(dialog, DWLP_USER, lParam);
            InitHelpPanel(dialog, *reinterpret_cast<HelpPanelState*>(lParam));
            return FALSE;  // Fokus selbst gesetzt.
        case WM_SIZE:
            LayoutHelpPanel(dialog);
            return TRUE;
        case WM_GETMINMAXINFO:
            if (state && state->minimum.cx > 0) {
                auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
                info->ptMinTrackSize.x = state->minimum.cx / 2;
                info->ptMinTrackSize.y = state->minimum.cy / 2;
            }
            return TRUE;
        case WM_COMMAND:
            if (LOWORD(wParam) == IDC_CMD_HELP_COPY && state) {
                CopyTextToClipboard(dialog, state->text);
                return TRUE;
            }
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
                EndDialog(dialog, IDCANCEL);
                return TRUE;
            }
            return FALSE;
        case WM_CLOSE:
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        default:
            return FALSE;
    }
}

}  // namespace

void ShowTextPanel(HWND owner, const std::wstring& title, const std::wstring& text) {
    HelpPanelState state;
    state.title = title;
    state.text = text;
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_CMD_HELP), owner, &HelpPanelProc,
                    reinterpret_cast<LPARAM>(&state));
    if (state.font) {
        DeleteObject(state.font);
    }
}

void ShowCommandLineHelpPanel() {
    ShowTextPanel(nullptr, std::wstring(), CommandLineHelpText());
}

bool WriteCommandLineHelp() {
    const std::wstring text = CommandLineHelpText();
    // Umgeleitet (Datei, Pipe): UTF-8 dorthin.
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out && out != INVALID_HANDLE_VALUE) {
        const DWORD type = GetFileType(out);
        if (type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE) {
            const int bytes = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr,
                                                  0, nullptr, nullptr);
            std::string utf8(static_cast<std::size_t>(std::max(0, bytes)), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), utf8.data(), bytes,
                                nullptr, nullptr);
            return WriteAll(out, utf8.data(), static_cast<DWORD>(utf8.size()));
        }
    }
    // Sonst die Konsole des Aufrufers. Sie wartet nicht auf ein GUI-Programm,
    // ihr Prompt steht schon da - daher die Leerzeile davor.
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
        return false;
    }
    HANDLE console = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 nullptr, OPEN_EXISTING, 0, nullptr);
    bool ok = false;
    if (console != INVALID_HANDLE_VALUE) {
        const std::wstring shown = L"\r\n" + text;
        DWORD written = 0;
        ok = WriteConsoleW(console, shown.c_str(), static_cast<DWORD>(shown.size()), &written, nullptr) != FALSE;
        CloseHandle(console);
    }
    FreeConsole();
    return ok;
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
