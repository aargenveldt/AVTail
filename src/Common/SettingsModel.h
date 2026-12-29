#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace avtail {

// Bausteine des Konfigurationsdialogs ([14]; docs/Decisions.md #45) ohne
// Fensterbezug, damit sie in AVTailSmokeTests geprueft werden koennen. Der
// Katalog der Optionen selbst (Texte, Gruppen) liegt in
// src/AVTail/SettingsCatalog.*.

// Alle Werte des Dialogs als Text, Schluessel = Name der Option. Der Dialog
// arbeitet nur mit dieser Form (Vergleich, Reset, Undo); die Anwendung
// liest die typisierte Fassung (AppSettings).
using SettingsValues = std::map<std::wstring, std::wstring>;

// --- Suchfilter ([14] "Eingabezeile fuer einen Suchfilter") ---

enum class SettingsSearchMode {
    AnyWord,   // ODER: mindestens ein Wort/Fragment kommt vor (Standard).
    AllWords,  // UND: alle Woerter/Fragmente, Reihenfolge egal.
    Exact,     // die ganze Eingabe als eine Zeichenkette.
};

// Zerlegt die Eingabe an Leerzeichen (AnyWord/AllWords) bzw. liefert sie
// als Ganzes (Exact). Leer = kein Filter.
std::vector<std::wstring> SearchTerms(const std::wstring& query, SettingsSearchMode mode);
// Trifft `text` die Begriffe? Ohne Gross-/Kleinschreibung. Keine Begriffe =
// immer ein Treffer.
bool SearchMatches(const std::wstring& text, const std::vector<std::wstring>& terms, SettingsSearchMode mode);
// Fuer gespeicherte Werte: "any", "all", "exact".
const wchar_t* SearchModeName(SettingsSearchMode mode);
std::optional<SettingsSearchMode> ParseSearchMode(const std::wstring& text);

// --- Zahlen ---

// Ganzzahl im Bereich; Leerzeichen am Rand erlaubt, sonst nur Ziffern und
// ein fuehrendes Minus. nullopt bei ungueltiger Eingabe oder ausserhalb.
std::optional<std::int64_t> ParseIntInRange(const std::wstring& text, std::int64_t minValue, std::int64_t maxValue);

// Farbe als "#RRGGBB" (ohne Gross-/Kleinschreibung) bzw. leer = Systemfarbe.
std::optional<std::uint32_t> ParseColorText(const std::wstring& text);  // COLORREF-Layout (0x00BBGGRR).
std::wstring ColorText(std::uint32_t colorRef);

// --- Symbolleiste ([14] "Konfiguration der Symbolleiste") ---

enum class ToolbarItem {
    Separator,
    Open,
    Close,
    FollowTail,
    Filter,
    WordWrap,
    Highlighting,
    ConfigSet,
    Encoding,
    FontFace,
    FontSize,
    FontBigger,
    FontSmaller,
    SpacingBigger,
    SpacingSmaller,
    Reset,
    Path,
    SpecialChars,  // [24]
};

enum class ToolbarItemKind { Separator, Button, Combo, Path };
ToolbarItemKind KindOf(ToolbarItem item);
// Alle Eintraege ausser dem Trenner in der Reihenfolge des Pools.
const std::vector<ToolbarItem>& AllToolbarItems();
// Fuer die gespeicherte Form ("Open", "FollowTail", ...).
const wchar_t* ToolbarItemName(ToolbarItem item);
std::optional<ToolbarItem> ParseToolbarItemName(const std::wstring& name);

// Beschriftung eines Buttons ([14]): nur Symbol, nur Text, beides.
enum class ButtonLabel { Icon, Text, IconAndText };
const wchar_t* ButtonLabelName(ButtonLabel label);
std::optional<ButtonLabel> ParseButtonLabel(const std::wstring& text);
// Naechste Anzeigeart beim Klick (Icon -> Text -> beides -> Icon).
ButtonLabel NextButtonLabel(ButtonLabel label);

inline constexpr int kMinPathWidthPx = 40;
inline constexpr int kMaxPathWidthPx = 4000;
inline constexpr int kDefaultPathWidthPx = 300;

struct ToolbarEntry {
    ToolbarItem item = ToolbarItem::Separator;
    ButtonLabel label = ButtonLabel::IconAndText;  // nur Buttons.
    bool spring = true;                            // nur Pfadfeld: Restbreite.
    int widthPx = kDefaultPathWidthPx;             // nur Pfadfeld ohne spring, bei 96 dpi.

    bool operator==(const ToolbarEntry& other) const;
    bool operator!=(const ToolbarEntry& other) const { return !(*this == other); }
};
using ToolbarLayout = std::vector<ToolbarEntry>;

// Standard ([14] "Standard"): wie bis [13] fest, ohne Schriftauswahl und
// Groessenauswahl, "Follow Tail" in einer eigenen Gruppe. Seit 1.9.0 stehen
// "Word Wrap" und "Special Characters" (nur Symbol) links der Schriftgroesse.
ToolbarLayout DefaultToolbarLayout();
// Gespeicherte Form: Eintraege durch ";" getrennt, je "Name" bzw.
// "Name:Anzeige" (Buttons) / "Path:spring" bzw. "Path:<px>"; Trenner "|";
// eine leere Leiste als "none".
std::wstring SerializeToolbarLayout(const ToolbarLayout& layout);
// Unbekannte Namen und doppelte Eintraege (ausser Trennern) entfallen;
// ein leerer oder voellig unlesbarer Text ergibt nullopt (= Standard).
std::optional<ToolbarLayout> ParseToolbarLayout(const std::wstring& text);
// Die Eintraege, die nicht in `layout` stehen (Pool, Reihenfolge von
// AllToolbarItems()).
std::vector<ToolbarItem> ToolbarPool(const ToolbarLayout& layout);

}  // namespace avtail
