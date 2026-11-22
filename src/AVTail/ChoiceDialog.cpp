#include "ChoiceDialog.h"

#include <commctrl.h>

namespace avtail {

int ShowChoiceDialog(HWND owner, const std::wstring& title, const std::wstring& instruction,
                     const std::wstring& content, const std::vector<ChoiceButton>& buttons, int defaultId,
                     int cancelId, bool warning) {
    std::vector<TASKDIALOG_BUTTON> items;
    items.reserve(buttons.size());
    for (const ChoiceButton& button : buttons) {
        items.push_back(TASKDIALOG_BUTTON{button.id, button.text.c_str()});
    }
    TASKDIALOGCONFIG config{};
    config.cbSize = sizeof(config);
    config.hwndParent = owner;
    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    config.pszWindowTitle = title.c_str();
    config.pszMainIcon = warning ? TD_WARNING_ICON : TD_INFORMATION_ICON;
    config.pszMainInstruction = instruction.c_str();
    config.pszContent = content.empty() ? nullptr : content.c_str();
    config.cButtons = static_cast<UINT>(items.size());
    config.pButtons = items.data();
    config.nDefaultButton = defaultId;
    int chosen = cancelId;
    if (FAILED(TaskDialogIndirect(&config, &chosen, nullptr, nullptr))) {
        return cancelId;
    }
    // Esc/Schliessen liefern IDCANCEL - der eigene Abbruch-Button hat
    // womoeglich eine andere Id.
    return chosen == IDCANCEL ? cancelId : chosen;
}

bool ConfirmWarning(HWND owner, const std::wstring& title, const std::wstring& instruction,
                    const std::wstring& content) {
    TASKDIALOGCONFIG config{};
    config.cbSize = sizeof(config);
    config.hwndParent = owner;
    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    config.pszWindowTitle = title.c_str();
    config.pszMainIcon = TD_WARNING_ICON;
    config.pszMainInstruction = instruction.c_str();
    config.pszContent = content.empty() ? nullptr : content.c_str();
    config.dwCommonButtons = TDCBF_OK_BUTTON | TDCBF_CANCEL_BUTTON;
    config.nDefaultButton = IDCANCEL;
    int chosen = IDCANCEL;
    if (FAILED(TaskDialogIndirect(&config, &chosen, nullptr, nullptr))) {
        return false;
    }
    return chosen == IDOK;
}

}  // namespace avtail
