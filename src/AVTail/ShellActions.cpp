#include "ShellActions.h"

#include <shellapi.h>
#include <shlobj.h>

#include <cstring>
#include <vector>

#include "DisplayText.h"

namespace avtail {

namespace {

bool IsUncPath(const std::wstring& path) {
    return path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\';
}

bool IsWindows10OrLater() {
    // Ohne versionhelpers.h: IsWindows10OrGreater() ist dort nur bei einem
    // Ziel >= Windows 10 deklariert, der x86-Build zielt auf Windows 7.
    // Liefert dank supportedOS-Eintrag im Manifest die echte Version.
    OSVERSIONINFOEXW version{};
    version.dwOSVersionInfoSize = sizeof(version);
    version.dwMajorVersion = 10;
    const DWORDLONG condition = VerSetConditionMask(0, VER_MAJORVERSION, VER_GREATER_EQUAL);
    return VerifyVersionInfoW(&version, VER_MAJORVERSION, condition) != FALSE;
}

// conhost.exe zum direkten Starten eines klassischen Konsolenfensters, leer
// wenn das nicht geht. Ab Windows 10: dort kann ein Standard-Terminal
// (Windows Terminal) neu gestartete Konsolenprogramme uebernehmen - ein
// unter conhost.exe gestartetes Programm bleibt dagegen immer im
// klassischen Fenster (Wunsch des Projektverantwortlichen, Abschnitt 25).
// Unter Windows 7 ist conhost.exe nicht zum direkten Start gedacht, dort
// gibt es aber auch keine Uebernahme. conhost.exe gibt es nur als
// 64-Bit-Programm: der x86-Build erreicht es unter WOW64 ueber "Sysnative"
// (System32 wird fuer ihn auf SysWOW64 umgeleitet).
std::wstring ClassicConsoleHost() {
    if (!IsWindows10OrLater()) {
        return std::wstring();
    }
    wchar_t windows[MAX_PATH] = {};
    if (GetSystemWindowsDirectoryW(windows, MAX_PATH) == 0) {
        return std::wstring();
    }
    BOOL wow64 = FALSE;
    IsWow64Process(GetCurrentProcess(), &wow64);
    const std::wstring path = std::wstring(windows) + (wow64 ? L"\\Sysnative" : L"\\System32") + L"\\conhost.exe";
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ? path
                                                                                                  : std::wstring();
}

}  // namespace

namespace {

// Ein Format in die (bereits geoeffnete, geleerte) Zwischenablage.
bool SetClipboardBytes(UINT format, const void* data, std::size_t bytes) {
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) {
        return false;
    }
    bool ok = false;
    if (void* target = GlobalLock(memory)) {
        std::memcpy(target, data, bytes);
        GlobalUnlock(memory);
        // Bei Erfolg gehoert der Speicher der Zwischenablage.
        ok = SetClipboardData(format, memory) != nullptr;
    }
    if (!ok) {
        GlobalFree(memory);
    }
    return ok;
}

}  // namespace

bool CopyTextToClipboard(HWND owner, const std::wstring& text, const std::string* html) {
    if (!OpenClipboard(owner)) {
        return false;
    }
    EmptyClipboard();
    bool ok = SetClipboardBytes(CF_UNICODETEXT, text.c_str(), (text.size() + 1) * sizeof(wchar_t));
    if (ok && html) {
        static const UINT htmlFormat = RegisterClipboardFormatW(L"HTML Format");
        ok = htmlFormat != 0 && SetClipboardBytes(htmlFormat, html->c_str(), html->size() + 1);
    }
    CloseClipboard();
    return ok;
}

bool OpenFileLocation(const std::wstring& filePath) {
    PIDLIST_ABSOLUTE item = ILCreateFromPathW(filePath.c_str());
    if (item) {
        const HRESULT result = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
        ILFree(item);
        if (SUCCEEDED(result)) {
            return true;
        }
    }
    // Datei nicht mehr vorhanden (oder Pfad fuer die Shell zu lang): dann
    // wenigstens das Verzeichnis zeigen.
    const std::wstring folder = FolderOf(filePath);
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr,
                                                   SW_SHOWNORMAL)) > 32;
}

bool OpenConsole(const std::wstring& folder) {
    wchar_t comSpec[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"ComSpec", comSpec, MAX_PATH) == 0) {
        wcscpy_s(comSpec, L"cmd.exe");
    }
    std::wstring commandLine = L"\"" + std::wstring(comSpec) + L"\"";
    const wchar_t* currentDirectory = folder.c_str();
    if (IsUncPath(folder)) {
        commandLine += L" /K pushd \"" + folder + L"\"";
        currentDirectory = nullptr;
    }
    // Immer ein klassisches Konsolenfenster: "conhost.exe cmd.exe ...", wo
    // moeglich (siehe ClassicConsoleHost()). conhost.exe ist selbst kein
    // Konsolenprogramm und oeffnet das Fenster - CREATE_NEW_CONSOLE nur beim
    // direkten Start von cmd.exe.
    DWORD creationFlags = CREATE_NEW_CONSOLE;
    const std::wstring host = ClassicConsoleHost();
    if (!host.empty()) {
        commandLine = L"\"" + host + L"\" " + commandLine;
        creationFlags = 0;
    }
    std::vector<wchar_t> mutableCommandLine(commandLine.begin(), commandLine.end());
    mutableCommandLine.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, mutableCommandLine.data(), nullptr, nullptr, FALSE, creationFlags, nullptr,
                        currentDirectory, &startup, &process)) {
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

std::wstring FindWindowsTerminal() {
    wchar_t path[MAX_PATH] = {};
    const DWORD length = SearchPathW(nullptr, L"wt.exe", nullptr, MAX_PATH, path, nullptr);
    return length > 0 && length < MAX_PATH ? std::wstring(path, length) : std::wstring();
}

bool OpenTerminal(const std::wstring& terminalPath, const std::wstring& folder) {
    // wt.exe zerlegt seine Kommandozeile selbst: ';' trennt Unterbefehle und
    // muss als "\;" maskiert werden; ein abschliessender Backslash vor dem
    // schliessenden Anfuehrungszeichen wuerde dieses maskieren ("C:\" ->
    // "C:\.").
    std::wstring directory;
    for (wchar_t c : folder) {
        if (c == L';') {
            directory += L'\\';
        }
        directory += c;
    }
    if (!directory.empty() && directory.back() == L'\\') {
        directory += L'.';
    }
    const std::wstring parameters = L"-d \"" + directory + L"\"";
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", terminalPath.c_str(), parameters.c_str(),
                                                   nullptr, SW_SHOWNORMAL)) > 32;
}

}  // namespace avtail
