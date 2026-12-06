#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>

#include "FilterInputModel.h"
#include "FilterLibrary.h"

namespace avtail {

// Bearbeitungsdialog fuer Filtergruppen ([20] "Bearbeitungsdialog fuer
// Filtergruppen", docs/Decisions.md #50). In der Groesse veraenderbar. Von
// oben nach unten:
// - Typauswahl (Radiobuttons "List of expressions" | "Scoped group"), "New",
// - Name und Beschreibung der Gruppe,
// - die Elementliste (GroupElementListView: Rolle, Optionen, Ausdruck,
//   Beschreibung),
// - Add, Update, Delete, Clear, Move up, Move down,
// - die Eingabe eines Elements (SearchInput mit dem Filter-Verlauf),
//   Statuszeile der Syntaxpruefung, Beschreibung des Elements,
// - die Makro-Eingabehilfe (Combobox, Info, Insert),
// - bei einer Scoped group "Max. lines per open group" und "Only one open
//   group at a time",
// - optional "Save as favorite" bzw. "Update favorite", "Save as new", OK
//   und Cancel.
//
// OK prueft die Gruppe (CheckFilterProgram); bei einem Befund bleibt der
// Dialog offen, das Element wird aktuell und die Statuszeile nennt den
// Grund. Wurde eine benannte Gruppe umbenannt, fragt OK, ob sie umbenannt
// oder als neue Gruppe abgelegt wird; ein Name, den schon eine andere Gruppe
// traegt, fuehrt zu einer Rueckfrage ([20] Nachtrag). "Save as new" haengt
// an einen vergebenen Namen still einen Zaehler an.
//
// Zwei Betriebsarten ([20] Nachtrag): modal (Run, aus dem Favoriten-Editor)
// und nicht modal (Show, aus der Filteransicht) - hoechstens ein nicht
// modaler Dialog zugleich, gebunden an sein Ziel (den Tab), ueber dem
// Hauptfenster.
class FilterGroupDialog {
public:
    enum class FavoriteOption { None, Save, Update };
    struct Result {
        FilterGroup group;
        // Der Ausgangsstand; leer nach "New". OK ersetzt ihn im Verlauf.
        FilterGroup origin;
        bool favorite = false;  // "Save as favorite" bzw. "Update favorite" angehakt.
        // Als neue Gruppe ablegen ("Save as new", Umbenennen als neue Gruppe,
        // OK nach "New") - der Ausgangsstand bleibt.
        bool asNew = false;
    };

    struct Params {
        HINSTANCE instance = nullptr;
        HWND owner = nullptr;
        HFONT uiFont = nullptr;
        HFONT inputFont = nullptr;
        FilterLibrary* history = nullptr;  // Verlauf und Favoriten (Liste, Namenspruefung).
        FilterGroup initial;  // eine gewaehlte Gruppe bzw. die Eingabe als Liste mit einem Element.
        FavoriteOption favoriteOption = FavoriteOption::None;
        int defaultMaxLines = 1000;  // Vorgabe fuer "Max. lines per open group".
        std::wstring titleSuffix;    // z.B. der Dateiname des Tabs.
    };

    // Modal. nullopt = Cancel.
    static std::optional<Result> Run(const Params& params);

    // Nicht modal: `onResult` bei OK bzw. "Save as new" (danach schliesst
    // der Dialog). Ist schon ein Dialog offen, wird er nur nach vorn geholt.
    using ResultCallback = std::function<void(const Result& result)>;
    static void Show(const Params& params, const void* target, ResultCallback onResult);
    // Der offene nicht modale Dialog: sein Ziel, nach vorn holen, schliessen
    // (ohne Uebernahme; z.B. wenn sein Tab geschlossen wird).
    static const void* OpenTarget();
    static void Activate();
    static void CloseFor(const void* target);
    // Aus der Nachrichtenschleife des Hauptfensters: true, wenn `msg` dem
    // Dialog gehoert und verarbeitet wurde (Tastatur des Dialogs).
    static bool Owns(HWND hwnd);
    static bool PreTranslateMessage(MSG& msg);
};

}  // namespace avtail
