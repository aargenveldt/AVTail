#pragma once

#include <windows.h>

#include <optional>
#include <string>

#include "FilterExport.h"

namespace avtail {

// Was der Speichern-Dialog des Textexports ([18]) sich fuer den naechsten
// Aufruf merkt - fuer die Sitzung, keine Option.
struct FilterExportMemory {
    std::wstring folder;
    FilterExportFormat format = FilterExportFormat::Text;
    FilterExportEncoding encoding = FilterExportEncoding::Utf8;
    bool append = false;
};

struct FilterExportChoice {
    std::wstring path;
    FilterExportOptions options;
};

// Speichern-Dialog von Windows mit Dateityp (= Format), Encoding und
// "Append if file exists". `baseName` ohne Endung - sie folgt dem Dateityp.
// `defaultFolder` gilt, solange weder `memory` noch Windows einen zuletzt
// benutzten Ordner kennen. Aktualisiert `memory` bei OK.
std::optional<FilterExportChoice> ShowFilterExportDialog(HWND owner, const std::wstring& baseName,
                                                         const std::wstring& defaultFolder,
                                                         FilterExportMemory& memory);

// Anzeigename eines Encodings (z.B. in Rueckfragen).
std::wstring ExportEncodingName(FilterExportEncoding encoding);

}  // namespace avtail
