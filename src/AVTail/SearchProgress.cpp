#include "SearchProgress.h"

#include <optional>
#include <thread>

#include "Strings.h"
#include "ContextHelp.h"
#include "resource.h"

namespace avtail {

namespace {

INT_PTR CALLBACK ProgressDialogProc(HWND dialog, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_INITDIALOG:
            SetHelpTopic(dialog, L"files.open");  // [23]
            SetWindowLongPtrW(dialog, DWLP_USER, lParam);
            return TRUE;
        case WM_COMMAND:
            if (LOWORD(wParam) == IDCANCEL) {
                auto* cancel = reinterpret_cast<std::atomic<bool>*>(GetWindowLongPtrW(dialog, DWLP_USER));
                if (cancel) {
                    *cancel = true;
                }
                EnableWindow(GetDlgItem(dialog, IDCANCEL), FALSE);
                return TRUE;
            }
            return FALSE;
        case WM_CLOSE:
            SendMessageW(dialog, WM_COMMAND, IDCANCEL, 0);
            return TRUE;
        default:
            return FALSE;
    }
}

std::wstring SearchText(const SearchState& state) {
    wchar_t text[256]{};
    swprintf_s(text, LoadStr(IDS_SEARCH_PROGRESS).c_str(), static_cast<unsigned>(state.directories.load()),
               static_cast<unsigned>(state.files.load()));
    return text;
}

}  // namespace

bool RunSearchWithProgress(HWND owner, HINSTANCE instance, const std::function<void(SearchState&)>& work) {
    SearchState state;
    return RunWithProgress(
        owner, instance, state.cancel, [&]() { work(state); }, [&]() { return SearchText(state); });
}

bool RunWithProgress(HWND owner, HINSTANCE instance, std::atomic<bool>& cancel, const std::function<void()>& work,
                     const std::function<std::wstring()>& text) {
    HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::thread worker([&]() {
        work();
        SetEvent(done);
    });

    const HCURSOR oldCursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    if (WaitForSingleObject(done, kSearchProgressDelayMs) != WAIT_OBJECT_0) {
        // Spuerbare Dauer: Dialog mit Abbrechen. Das Hauptfenster bleibt
        // gesperrt, bis die Suche fertig ist (keine zweite Suche, kein
        // Schliessen mittendrin).
        const bool ownerEnabled = owner && IsWindowEnabled(owner);
        if (ownerEnabled) {
            EnableWindow(owner, FALSE);
        }
        HWND dialog = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_SEARCH_PROGRESS), owner, &ProgressDialogProc,
                                         reinterpret_cast<LPARAM>(&cancel));
        if (dialog) {
            SetDlgItemTextW(dialog, IDC_SEARCH_PROGRESS_TEXT, text().c_str());
            ShowWindow(dialog, SW_SHOW);
        }
        std::optional<int> quitCode;
        for (;;) {
            const DWORD wait = quitCode ? WaitForSingleObject(done, 100)
                                        : MsgWaitForMultipleObjects(1, &done, FALSE, 100, QS_ALLINPUT);
            if (wait == WAIT_OBJECT_0) {
                break;
            }
            MSG msg{};
            while (!quitCode && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    // Nach der Suche erneut zustellen - die Hauptschleife
                    // soll ihn sehen.
                    cancel = true;
                    quitCode = static_cast<int>(msg.wParam);
                    break;
                }
                if (!dialog || !IsDialogMessageW(dialog, &msg)) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
            }
            if (dialog) {
                SetDlgItemTextW(dialog, IDC_SEARCH_PROGRESS_TEXT, text().c_str());
            }
            SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        }
        if (ownerEnabled) {
            EnableWindow(owner, TRUE);
        }
        if (dialog) {
            DestroyWindow(dialog);
        }
        if (owner) {
            SetForegroundWindow(owner);
        }
        if (quitCode) {
            PostQuitMessage(*quitCode);
        }
    }
    worker.join();
    CloseHandle(done);
    SetCursor(oldCursor);
    return !cancel;
}

}  // namespace avtail
