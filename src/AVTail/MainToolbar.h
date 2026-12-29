#pragma once

#include <windows.h>

#include <commctrl.h>

#include <functional>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "EncodingChoice.h"
#include "FontList.h"
#include "SettingsModel.h"

namespace avtail {

// Die Symbolleiste unter dem Hauptmenue ([12] GUI (in Phasen).md, Phase 4;
// docs/Decisions.md #27).
//
// Aufbau: ein eigenes Host-Fenster (Hoehe der Leiste, volle Breite) mit
// - einem nativen Toolbar-Control (ToolbarWindow32, flach) fuer die Buttons -
//   je nach Layout mit Symbol, Text oder beidem (TBSTYLE_EX_MIXEDBUTTONS;
//   Tooltips ueber TBN_GETINFOTIP);
// - den Comboboxen und dem Pfadfeld als echte Steuerelemente. Sie sind
//   Geschwister des Toolbar-Controls (nicht seine Kinder) und liegen ueber
//   Platzhaltern (Trennelemente passender Breite) in der Leiste - so kommen
//   alle ihre Benachrichtigungen direkt beim Host an.
//
// Inhalt und Reihenfolge bestimmt das Layout ([14], SetLayout()); nicht
// enthaltene Steuerelemente bleiben unsichtbar. "Follow Tail" zeichnet die
// Leiste selbst: gruen "Following" bzw. bernsteinfarben "Paused" (Farben aus
// den Einstellungen), im Hochkontrastmodus die Systemdarstellung.
//
// Die Leiste kennt keine Tabs: sie meldet Bedienungen als Event an das
// Hauptfenster, und das Hauptfenster gibt ihr per Update() den Stand des
// aktiven Tabs zurueck. Update() loest selbst keine Events aus.
class MainToolbar {
public:
    struct Event {
        enum class Kind {
            Open,
            Close,
            Follow,          // `flag`
            Filter,          // `flag`
            WordWrap,        // `flag` - Hauptansicht (Phase 6)
            Highlighting,
            Encoding,        // `encoding`
            FontFace,        // `text`
            FontSize,        // `value`
            FontBigger,
            FontSmaller,
            SpacingBigger,
            SpacingSmaller,
            Reset,
            ConfigSet,       // `text`: Id des gewaehlten Satzes (Phase 13)
            EditConfigSets,  // letzter Eintrag der Satz-Auswahl
            SpecialChars,    // `flag` - [24] Kuerzel an/aus im aktiven Tab
        };
        Kind kind = Kind::Open;
        bool flag = false;
        int value = 0;
        std::wstring text;
        EncodingChoice encoding;
    };
    using EventCallback = std::function<void(const Event& event)>;

    // Was die Leiste anzeigt - der Stand des aktiven Tabs.
    struct State {
        bool hasTab = false;
        bool following = true;
        bool filterVisible = false;
        bool wordWrap = false;           // Hauptansicht des aktiven Tabs.
        bool specialChars = false;       // [24] Sonderzeichen sichtbar (Modus nicht "Off").
        EncodingChoice encoding;
        std::wstring effectiveEncoding;  // fuer "Auto (UTF-8)".
        std::wstring fontFace;           // tatsaechlich verwendete Schrift.
        int fontSize = 10;
        bool canFontBigger = false;
        bool canFontSmaller = false;
        bool canSpacingBigger = false;
        bool canSpacingSmaller = false;
        std::wstring pathText;           // "C:\...\x.log (1.2 MiB)".
        // Auswahl des Konfigurationssatzes (Phase 13): Id und Name in der
        // Reihenfolge der Auswahlliste, dazu der Satz des aktiven Tabs.
        std::vector<std::pair<std::wstring, std::wstring>> configSets;
        std::wstring configSetId;
    };

    static constexpr int kMinFontSize = 4;
    static constexpr int kMaxFontSize = 99;

    MainToolbar() = default;
    ~MainToolbar();

    MainToolbar(const MainToolbar&) = delete;
    MainToolbar& operator=(const MainToolbar&) = delete;

    // `uiFont`: Schrift fuer Texte/Steuerelemente (gehoert dem Aufrufer).
    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont);
    void SetEventCallback(EventCallback callback) { eventCallback_ = std::move(callback); }

    HWND Handle() const { return host_; }
    int Height() const { return height_; }
    // Positioniert die Leiste (volle Breite) und richtet das Pfadfeld auf
    // die Restbreite aus.
    void SetBounds(int x, int y, int width);

    void Update(const State& state);
    // Baut die Leiste nach `layout` neu auf ([14]).
    void SetLayout(const ToolbarLayout& layout);
    // Farben/Hochkontrast geaendert: neu zeichnen.
    void Refresh();

    // Eintraege der Groessen- und der Kodierungsauswahl - auch fuer die
    // Gegenstuecke im Hauptmenue (View -> Font Size, View -> Encoding).
    static std::span<const int> FontSizes();
    static std::span<const EncodingChoice::Kind> EncodingKinds();

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ComboEditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                                  DWORD_PTR refData);

    void CreateToolbar();
    void CreateControls();
    void Layout();
    void PositionOverPlaceholder(HWND control, int buttonIndex, int width);
    HWND ControlOf(ToolbarItem item) const;
    int PlaceholderWidth(ToolbarItem item) const;
    int IndexOf(ToolbarItem item) const;  // Index in der Leiste, -1 = nicht enthalten.
    void UpdateFollowButton();
    LRESULT OnCustomDraw(NMTBCUSTOMDRAW& draw);
    bool DrawFollowButton(NMTBCUSTOMDRAW& draw);
    void OnGetInfoTip(NMTBGETINFOTIPW& tip);
    // Tooltips der Comboboxen und des Pfadfelds (eigenes Tooltip-Fenster:
    // sie sind keine Buttons des Toolbar-Controls).
    void CreateControlTips();
    void OnControlTip(NMTTDISPINFOW& info);

    void OnCommand(int id, int code, HWND control);
    void CommitCombo(HWND combo);
    void CommitEncodingText();
    void CommitFontText();
    void CommitSizeText();
    void AutoCompleteFont();
    void ShowEncoding();
    void ShowFont();
    void ShowSize();
    void ShowConfigSets();
    void Fire(const Event& event);

    HINSTANCE instance_ = nullptr;
    HWND host_ = nullptr;
    HWND toolbar_ = nullptr;
    HWND configSetCombo_ = nullptr;
    HWND encodingCombo_ = nullptr;
    HWND fontCombo_ = nullptr;
    HWND sizeCombo_ = nullptr;
    HWND pathEdit_ = nullptr;
    HWND controlTips_ = nullptr;
    std::wstring controlTipText_;  // Puffer fuer TTN_GETDISPINFO.
    HFONT uiFont_ = nullptr;
    HIMAGELIST images_ = nullptr;
    int iconSize_ = 16;
    int followImage_ = -1;  // Bilder des Follow-Schalters in images_.
    int specialImage_ = -1;  // [24] "Special Characters" (gezeichnetes Pilcrow).
    int specialDisabledImage_ = -1;  // Dasselbe in hellem Grau (ausgegraut).
    int pauseImage_ = -1;
    HBITMAP followGlyph_ = nullptr;  // schwarz, fuer die eigene Darstellung.
    HBITMAP pauseGlyph_ = nullptr;
    int followWidth_ = 0;  // feste Breite des Follow-Schalters (laengste Beschriftung).
    ToolbarLayout layout_;
    int height_ = 0;
    int width_ = 0;

    EventCallback eventCallback_;
    State state_;
    bool updating_ = false;  // Update() setzt Steuerelemente - keine Events.
    bool initialized_ = false;  // erstes Update() setzt alles.
    // Beschriftung je Button des Layouts - muss fuer das Toolbar-Control
    // bestehen bleiben (Index = Index in der Leiste).
    std::vector<std::wstring> buttonTexts_;
    std::size_t lastFontTextLength_ = 0;

    FontComboSupport fontList_;
};

}  // namespace avtail
