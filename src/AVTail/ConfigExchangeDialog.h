#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <vector>

#include "ConfigExchange.h"
#include "ConfigTransfer.h"

namespace avtail {

// Auswahl beim Export bzw. Import der Konfiguration ([15] "Teilweiser
// Export und Import", "Ersetzen oder Zusammenfuehren"): ein Baum mit den
// Bereichen (Konfigurationsoptionen, Konfigurationssaetze, Fast-Open-
// Gruppen) und ihren Eintraegen, jeweils mit Checkbox. Export: dazu
// "Mit Erlaeuterungen exportieren". Import: je Bereich Ersetzen oder
// Zusammenfuehren. Modal (Dialogvorlage IDD_CONFIG_EXCHANGE).

// Vorgabe: alles ausgewaehlt.
std::optional<ExchangeSelection> ShowExportSelection(HINSTANCE instance, HWND owner, const std::vector<ConfigSet>& sets,
                                                     const std::vector<FastOpenGroup>& groups);

// Nur die Bereiche, die die Datei enthaelt; Vorgabe: alles ausgewaehlt,
// Zusammenfuehren.
std::optional<ExchangeSelection> ShowImportSelection(HINSTANCE instance, HWND owner, const std::wstring& path,
                                                     const exchange::ImportData& data);

}  // namespace avtail
