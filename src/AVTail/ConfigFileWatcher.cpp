#include "ConfigFileWatcher.h"

#include "LogText.h"
#include "Logging.h"

namespace avtail {

ConfigFileWatcher::~ConfigFileWatcher() { Stop(); }

void ConfigFileWatcher::Start(HWND target, UINT message, const std::wstring& folder) {
    if (Running() && folder == folder_ && target == target_ && message == message_) {
        return;
    }
    Stop();
    const HANDLE change = FindFirstChangeNotificationW(
        folder.c_str(), FALSE,
        FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE);
    if (change == INVALID_HANDLE_VALUE) {
        AVTAIL_LOG_WRN(L"Configuration folder " + log::Quote(folder) + L" cannot be watched (" +
                       log::ErrorText(GetLastError()) + L") - changes are checked when the window is activated");
        return;
    }
    stop_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop_) {
        FindCloseChangeNotification(change);
        return;
    }
    target_ = target;
    message_ = message;
    folder_ = folder;
    posted_ = false;
    thread_ = std::thread([this, change] { Run(change); });
    AVTAIL_LOG_INF(L"Watching the configuration folder " + log::Quote(folder_));
}

void ConfigFileWatcher::Stop() {
    if (!thread_.joinable()) {
        return;
    }
    SetEvent(stop_);
    thread_.join();
    CloseHandle(stop_);
    stop_ = nullptr;
    AVTAIL_LOG_INF(L"Configuration folder no longer watched: " + log::Quote(folder_));
    folder_.clear();
}

void ConfigFileWatcher::Run(HANDLE change) {
    const HANDLE handles[] = {stop_, change};
    for (;;) {
        const DWORD result = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
        if (result != WAIT_OBJECT_0 + 1) {
            break;  // Stop oder Fehler.
        }
        if (!posted_.exchange(true)) {
            PostMessageW(target_, message_, 0, 0);
        }
        if (!FindNextChangeNotification(change)) {
            AVTAIL_LOG_WRN(L"Watching the configuration folder ended: " + log::ErrorText(GetLastError()));
            break;
        }
    }
    FindCloseChangeNotification(change);
}

}  // namespace avtail
