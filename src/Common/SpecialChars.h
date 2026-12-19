#pragma once

#include <cstddef>
#include <optional>
#include <string>

namespace avtail {

// [24] Anzeige von Steuerzeichen: welche Zeichen eines (UTF-16-)Zeilentexts
// beim Zeichnen ersetzt werden und durch welches Kuerzel - reine Logik ohne
// GDI, damit sie in AVTailSmokeTests geprueft werden kann. Der Text selbst
// bleibt unveraendert; nur Messen und Zeichnen (TextViewBase) verwenden das.
namespace specialchars {

// Darstellung von Steuerzeichen (Option ControlChars).
enum class Mode {
    Off,          // wie bisher - das Ergebnis haengt von Schrift/Zeichensatz ab.
    Replacement,  // ein festes Ersatzzeichen.
    Abbreviation, // Kuerzel-Kaestchen (Standard).
};

enum class Kind {
    None,     // normales Zeichen.
    Tab,      // U+0009 - eigene Behandlung (TabWidth, Tab-Pfeil).
    Control,  // C0 (ohne Tab), DEL, C1.
    Format,   // unsichtbare Unicode-Zeichen (Bidi, Zero Width, BOM, Tags ...).
};

// Art des Codepunkts `cp`.
Kind Classify(char32_t cp);

// Kuerzel des Codepunkts: "ESC", "RLO", "TAG A", sonst "U+XXXX"/"U+XXXXX".
std::wstring Label(char32_t cp);

// Welche Zeichen tatsaechlich ersetzt werden.
struct Options {
    Mode mode = Mode::Abbreviation;
    bool formatChars = true;  // ShowUnicodeFormatChars.
};

// Ein Zeichen ab text[i], das gezeichnet anders als normal erscheint: der
// Codepunkt, seine Art und die Zahl der UTF-16-Einheiten (1 oder 2).
struct Hit {
    char32_t cp = 0;
    Kind kind = Kind::None;
    std::size_t units = 1;
};

// Das Zeichen ab text[i] - Kind::None, wenn es unter `options` normal
// gezeichnet wird. Ein Tab ist immer besonders (feste Breite), auch im
// Modus Off.
Hit At(const wchar_t* text, std::size_t count, std::size_t i, const Options& options);

// Index des ersten besonderen Zeichens ab `from` (count, wenn keins) - der
// schnelle Weg fuer Zeilen ohne Sonderzeichen.
std::size_t FindFirst(const wchar_t* text, std::size_t count, std::size_t from, const Options& options);

// Ersatzzeichen (ControlCharReplacement): genau ein Codepunkt, kein
// Steuer-, Format- oder Leerzeichen.
bool IsValidReplacement(const std::wstring& text);

// [24] Phase 6: Breite eines Tabs, der bei `x` (Pixel ab Anfang des
// Zeilentexts, >= 0) beginnt, bis zum naechsten Tabstopp im Raster
// `stopPx`. Steht er genau auf einem Stopp, reicht er bis zum naechsten;
// stopPx <= 0: Breite 0.
int TabStopWidth(int x, int stopPx);

// Namen der Modi in Registry und TOML ("Off", "Replacement", "Abbreviation"),
// gross/klein egal beim Lesen.
const wchar_t* ModeName(Mode mode);
std::optional<Mode> ParseModeName(const std::wstring& name);
constexpr wchar_t kDefaultReplacement[] = L"\u00BF";

}  // namespace specialchars

}  // namespace avtail
