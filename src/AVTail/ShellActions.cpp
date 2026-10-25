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

}  // namespace

bool CopyTextToClipboard(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) {
        return false;
    }
    bool ok = false;
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (memory) {
        void* target = GlobalLock(memory);
        if (target) {
            std::memcpy(target, text.c_str(), bytes);
            GlobalUnlock(memory);
            EmptyClipboard();
            // Bei Erfolg gehoert der Speicher der Zwischenablage.
            ok = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
        }
        if (!ok) {
            GlobalFree(memory);
        }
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
    std::vector<wchar_t> mutableCommandLine(commandLine.begin(), commandLine.end());
    mutableCommandLine.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, mutableCommandLine.data(), nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr,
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
