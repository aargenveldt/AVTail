#include "OpenFileDialog.h"

#include <shobjidl.h>
#include <wrl/client.h>

#include "Strings.h"
#include "resource.h"

using Microsoft::WRL::ComPtr;

namespace avtail {

namespace {

constexpr DWORD kFollowTailCheckId = 1;

}  // namespace

std::optional<OpenFileDialogResult> ShowOpenFileDialog(HWND owner, bool followTailDefault) {
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return std::nullopt;
    }

    // Reihenfolge laut [12]; "All files" ist voreingestellt (1-basiert: 3).
    const std::wstring textFiles = LoadStr(IDS_FILTER_TEXT_FILES);
    const std::wstring logFiles = LoadStr(IDS_FILTER_LOG_FILES);
    const std::wstring allFiles = LoadStr(IDS_FILTER_ALL_FILES);
    const COMDLG_FILTERSPEC filters[] = {
        {textFiles.c_str(), L"*.txt"},
        {logFiles.c_str(), L"*.log"},
        {allFiles.c_str(), L"*.*"},
    };
    dialog->SetFileTypes(ARRAYSIZE(filters), filters);
    dialog->SetFileTypeIndex(3);

    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST |
                       FOS_ALLOWMULTISELECT);

    ComPtr<IFileDialogCustomize> customize;
    if (SUCCEEDED(dialog.As(&customize))) {
        customize->AddCheckButton(kFollowTailCheckId, LoadStr(IDS_OPEN_FOLLOW_TAIL).c_str(),
                                  followTailDefault ? TRUE : FALSE);
    }

    if (FAILED(dialog->Show(owner))) {
        return std::nullopt;  // includes HRESULT_FROM_WIN32(ERROR_CANCELLED).
    }

    OpenFileDialogResult result;
    result.followTail = followTailDefault;
    if (customize) {
        BOOL checked = followTailDefault ? TRUE : FALSE;
        if (SUCCEEDED(customize->GetCheckButtonState(kFollowTailCheckId, &checked))) {
            result.followTail = checked != FALSE;
        }
    }

    ComPtr<IShellItemArray> items;
    if (FAILED(dialog->GetResults(&items))) {
        return std::nullopt;
    }
    DWORD count = 0;
    items->GetCount(&count);
    for (DWORD i = 0; i < count; ++i) {
        ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        if (SUCCEEDED(items->GetItemAt(i, &item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            result.paths.emplace_back(path);
            CoTaskMemFree(path);
        }
    }
    if (result.paths.empty()) {
        return std::nullopt;
    }
    return result;
}

}  // namespace avtail
