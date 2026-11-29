#include "FilterExportDialog.h"

#include <shobjidl.h>
#include <wrl/client.h>

#include <cwchar>
#include <iterator>

#include "Strings.h"
#include "resource.h"

using Microsoft::WRL::ComPtr;

namespace avtail {

namespace {

// Ids der zusaetzlichen Elemente (IFileDialogCustomize).
constexpr DWORD kEncodingGroup = 1;
constexpr DWORD kEncodingCombo = 2;
constexpr DWORD kAppendCheck = 3;
constexpr DWORD kCurrentFirstCheck = 4;  // nur Spool.

// Dateitypen in der Reihenfolge der Liste (1-basiert im Dialog).
struct TypeInfo {
    UINT label;
    const wchar_t* spec;
    const wchar_t* extension;
    FilterExportFormat format;
};
constexpr TypeInfo kTypes[] = {
    {IDS_FX_TYPE_TEXT, L"*.txt", L"txt", FilterExportFormat::Text},
    {IDS_FX_TYPE_COLUMNS, L"*.tsv", L"tsv", FilterExportFormat::Columns},
    {IDS_FX_TYPE_JSONL, L"*.jsonl", L"jsonl", FilterExportFormat::JsonLines},
    {IDS_FILTER_ALL_FILES, L"*.*", L"txt", FilterExportFormat::Text},  // wie Text only.
};

constexpr FilterExportEncoding kEncodings[] = {
    FilterExportEncoding::Utf8,
    FilterExportEncoding::Utf8Bom,
    FilterExportEncoding::Utf16LE,
    FilterExportEncoding::Ansi,
};

UINT TypeIndexOf(FilterExportFormat format) {
    for (UINT i = 0; i < std::size(kTypes); ++i) {
        if (kTypes[i].format == format) {
            return i + 1;
        }
    }
    return 1;
}

const TypeInfo& TypeAt(UINT index) {
    return kTypes[index >= 1 && index <= std::size(kTypes) ? index - 1 : 0];
}

// Encoding-Auswahl je Dateityp: bei JSON Lines fest UTF-8 und gesperrt;
// die vorher gewaehlte kommt beim Zurueckwechseln wieder.
class ExportEvents : public IFileDialogEvents, public IFileDialogControlEvents {
public:
    explicit ExportEvents(FilterExportEncoding encoding) : chosen_(encoding) {}

    IFACEMETHODIMP QueryInterface(REFIID riid, void** object) override {
        if (!object) {
            return E_POINTER;
        }
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IFileDialogEvents)) {
            *object = static_cast<IFileDialogEvents*>(this);
        } else if (riid == __uuidof(IFileDialogControlEvents)) {
            *object = static_cast<IFileDialogControlEvents*>(this);
        } else {
            *object = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return ++references_; }
    IFACEMETHODIMP_(ULONG) Release() override {
        const ULONG count = --references_;
        if (count == 0) {
            delete this;
        }
        return count;
    }

    // IFileDialogEvents
    IFACEMETHODIMP OnFileOk(IFileDialog*) override { return S_OK; }
    IFACEMETHODIMP OnFolderChanging(IFileDialog*, IShellItem*) override { return S_OK; }
    IFACEMETHODIMP OnFolderChange(IFileDialog*) override { return S_OK; }
    IFACEMETHODIMP OnSelectionChange(IFileDialog*) override { return S_OK; }
    IFACEMETHODIMP OnShareViolation(IFileDialog*, IShellItem*, FDE_SHAREVIOLATION_RESPONSE*) override { return S_OK; }
    IFACEMETHODIMP OnTypeChange(IFileDialog* dialog) override {
        UINT index = 1;
        dialog->GetFileTypeIndex(&index);
        dialog->SetDefaultExtension(TypeAt(index).extension);
        ApplyType(dialog, TypeAt(index).format);
        return S_OK;
    }
    IFACEMETHODIMP OnOverwrite(IFileDialog* dialog, IShellItem*, FDE_OVERWRITE_RESPONSE* response) override {
        // Mit "Append" wird nichts ueberschrieben - keine Rueckfrage.
        ComPtr<IFileDialogCustomize> customize;
        BOOL append = FALSE;
        if (SUCCEEDED(dialog->QueryInterface(IID_PPV_ARGS(&customize)))) {
            customize->GetCheckButtonState(kAppendCheck, &append);
        }
        if (response) {
            *response = append ? FDEOR_ACCEPT : FDEOR_DEFAULT;
        }
        return S_OK;
    }

    // IFileDialogControlEvents
    IFACEMETHODIMP OnItemSelected(IFileDialogCustomize*, DWORD control, DWORD item) override {
        if (control == kEncodingCombo && !jsonLines_ && item < std::size(kEncodings)) {
            chosen_ = kEncodings[item];
        }
        return S_OK;
    }
    IFACEMETHODIMP OnButtonClicked(IFileDialogCustomize*, DWORD) override { return S_OK; }
    IFACEMETHODIMP OnCheckButtonToggled(IFileDialogCustomize*, DWORD, BOOL) override { return S_OK; }
    IFACEMETHODIMP OnControlActivating(IFileDialogCustomize*, DWORD) override { return S_OK; }

    void ApplyType(IFileDialog* dialog, FilterExportFormat format) {
        ComPtr<IFileDialogCustomize> customize;
        if (FAILED(dialog->QueryInterface(IID_PPV_ARGS(&customize)))) {
            return;
        }
        jsonLines_ = format == FilterExportFormat::JsonLines;
        const FilterExportEncoding shown = EffectiveExportEncoding(format, chosen_);
        for (DWORD i = 0; i < std::size(kEncodings); ++i) {
            if (kEncodings[i] == shown) {
                customize->SetSelectedControlItem(kEncodingCombo, i);
            }
        }
        customize->SetControlState(kEncodingCombo, jsonLines_ ? CDCS_VISIBLE : CDCS_ENABLEDVISIBLE);
    }

    FilterExportEncoding Chosen() const { return chosen_; }

private:
    ~ExportEvents() = default;
    FilterExportEncoding chosen_;
    bool jsonLines_ = false;
    ULONG references_ = 1;
};

}  // namespace

std::wstring ExportEncodingName(FilterExportEncoding encoding) {
    switch (encoding) {
        case FilterExportEncoding::Utf8: return LoadStr(IDS_FX_ENC_UTF8);
        case FilterExportEncoding::Utf8Bom: return LoadStr(IDS_FX_ENC_UTF8_BOM);
        case FilterExportEncoding::Utf16LE: return LoadStr(IDS_FX_ENC_UTF16);
        case FilterExportEncoding::Ansi: {
            wchar_t text[128];
            swprintf_s(text, LoadStr(IDS_FX_ENC_ANSI).c_str(), static_cast<unsigned>(GetACP()));
            return text;
        }
    }
    return {};
}

std::optional<FilterExportChoice> ShowFilterExportDialog(HWND owner, const std::wstring& baseName,
                                                         const std::wstring& defaultFolder,
                                                         FilterExportMemory& memory, bool spool) {
    ComPtr<IFileSaveDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return std::nullopt;
    }
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_OVERWRITEPROMPT);
    dialog->SetTitle(LoadStr(spool ? IDS_SP_DIALOG_TITLE : IDS_FX_DIALOG_TITLE).c_str());

    std::wstring labels[std::size(kTypes)];
    COMDLG_FILTERSPEC filters[std::size(kTypes)];
    for (std::size_t i = 0; i < std::size(kTypes); ++i) {
        labels[i] = LoadStr(kTypes[i].label);
        filters[i] = COMDLG_FILTERSPEC{labels[i].c_str(), kTypes[i].spec};
    }
    dialog->SetFileTypes(static_cast<UINT>(std::size(filters)), filters);
    const UINT typeIndex = TypeIndexOf(memory.format);
    dialog->SetFileTypeIndex(typeIndex);
    dialog->SetDefaultExtension(TypeAt(typeIndex).extension);
    dialog->SetFileName((baseName + L"." + TypeAt(typeIndex).extension).c_str());
    if (!memory.folder.empty()) {
        ComPtr<IShellItem> folder;
        if (SUCCEEDED(SHCreateItemFromParsingName(memory.folder.c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
            dialog->SetFolder(folder.Get());
        }
    } else if (!defaultFolder.empty()) {
        ComPtr<IShellItem> folder;
        if (SUCCEEDED(SHCreateItemFromParsingName(defaultFolder.c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
            dialog->SetDefaultFolder(folder.Get());
        }
    }

    ComPtr<IFileDialogCustomize> customize;
    if (SUCCEEDED(dialog.As(&customize))) {
        customize->StartVisualGroup(kEncodingGroup, LoadStr(IDS_FX_ENCODING).c_str());
        customize->AddComboBox(kEncodingCombo);
        for (DWORD i = 0; i < std::size(kEncodings); ++i) {
            customize->AddControlItem(kEncodingCombo, i, ExportEncodingName(kEncodings[i]).c_str());
        }
        customize->EndVisualGroup();
        customize->AddCheckButton(kAppendCheck, LoadStr(IDS_FX_APPEND).c_str(), memory.append ? TRUE : FALSE);
        if (spool) {
            customize->AddCheckButton(kCurrentFirstCheck, LoadStr(IDS_SP_WRITE_CURRENT).c_str(),
                                      memory.writeCurrentFirst ? TRUE : FALSE);
        }
    }
    ExportEvents* events = new ExportEvents(memory.encoding);
    events->ApplyType(dialog.Get(), memory.format);
    DWORD cookie = 0;
    const bool advised = SUCCEEDED(dialog->Advise(events, &cookie));

    std::optional<FilterExportChoice> result;
    if (SUCCEEDED(dialog->Show(owner))) {
        ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            UINT index = 1;
            dialog->GetFileTypeIndex(&index);
            BOOL append = FALSE;
            BOOL currentFirst = FALSE;
            if (customize) {
                customize->GetCheckButtonState(kAppendCheck, &append);
                if (spool) {
                    customize->GetCheckButtonState(kCurrentFirstCheck, &currentFirst);
                }
            }
            FilterExportChoice choice;
            choice.path = path;
            CoTaskMemFree(path);
            choice.options.format = TypeAt(index).format;
            choice.options.encoding = EffectiveExportEncoding(choice.options.format, events->Chosen());
            choice.options.append = append != FALSE;
            choice.writeCurrentFirst = currentFirst != FALSE;
            memory.writeCurrentFirst = choice.writeCurrentFirst;
            memory.format = choice.options.format;
            memory.encoding = events->Chosen();
            memory.append = choice.options.append;
            const std::size_t slash = choice.path.find_last_of(L"\\/");
            if (slash != std::wstring::npos) {
                memory.folder = choice.path.substr(0, slash);
            }
            result = std::move(choice);
        }
    }
    if (advised) {
        dialog->Unadvise(cookie);
    }
    events->Release();
    return result;
}

}  // namespace avtail
