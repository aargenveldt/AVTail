#pragma once

#include <windows.h>

#include <optional>

#include "FilterInputModel.h"
#include "FilterLibrary.h"

namespace avtail {

// Bearbeitungsdialog fuer Filtergruppen ([20] "Bearbeitungsdialog fuer
// Filtergruppen", docs/Decisions.md #51). Modal, in der Groesse
// veraenderbar. Von oben nach unten:
// - Typauswahl (Radiobuttons "List of expressions" | "Scoped group"),
// - Name und Beschreibung der Gruppe,
// - die Elementliste (GroupElementListView: Rolle, Optionen, Ausdruck,
//   Beschreibung),
// - Add, Update, Delete, Clear, Move up, Move down,
// - die Eingabe eines Elements (SearchInput mit dem Filter-Verlauf),
//   Statuszeile der Syntaxpruefung, Beschreibung des Elements,
// - die Makro-Eingabehilfe (Combobox, Info, Insert),
// - bei einer Scoped group "Max. lines per open group" und "Only one open
//   group at a time",
// - optional "Save as favorite" bzw. "Update favorite", OK und Cancel.
//
// OK prueft die Gruppe (CheckFilterProgram); bei einem Befund bleibt der
// Dialog offen, das Element wird aktuell und die Statuszeile nennt den
// Grund.
class FilterGroupDialog {
public:
    enum class FavoriteOption { None, Save, Update };
    struct Result {
        FilterGroup group;
        bool favorite = false;  // "Save as favorite" bzw. "Update favorite" angehakt.
    };

    // `initial`: Ausgangsstand (eine gewaehlte Gruppe oder die Eingabe als
    // Liste mit einem Element). `defaultMaxLines`: Vorgabe der
    // Programmkonfiguration fuer "Max. lines per open group". nullopt =
    // Cancel.
    static std::optional<Result> Run(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT inputFont,
                                     FilterLibrary* history, const FilterGroup& initial, FavoriteOption favoriteOption,
                                     int defaultMaxLines);
};

}  // namespace avtail
