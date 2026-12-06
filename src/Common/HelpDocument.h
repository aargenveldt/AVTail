#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "FilterInputModel.h"
#include "Matcher.h"

namespace avtail::help {

// Benutzerhilfe und Cheat-Sheets ([23] Hilfe und Cheat-Sheets.md,
// docs/Decisions.md #53): die fensterlose Logik - Markdown-Teilmenge parsen,
// Themenbaum, Ausgabe als RTF (RichEdit), HTML, Klartext und Markdown,
// Volltextsuche und Pruefung der Inhalte. Per Smoke-Test pruefbar; Fenster,
// Laufzeitbilder und Kontexthilfe liegen in src/AVTail.
//
// Quelle: die Dateien unter docs/help/<Sprache>/, beim Build zu einem Text
// zusammengefuegt (cmake/GenerateHelpContent.cmake). Jede Datei beginnt dort
// mit einer Zeile "<!-- @file <Pfad> -->"; Dateien unter "cheatsheets/" sind
// Cheat-Sheets.

// --- Inline ---------------------------------------------------------------

enum SpanStyle : std::uint8_t {
    kBold = 1,
    kItalic = 2,
    kCode = 4,
    kStrike = 8,
    kKbd = 16,
};

struct Span {
    std::wstring text;    // bei einem Bild: der Alt-Text.
    std::uint8_t style = 0;
    std::wstring link;    // "#themen-id" bzw. "https://..."; leer = kein Link.
    std::wstring image;   // Name nach "avtail:" (Laufzeitbild); leer = kein Bild.
    bool lineBreak = false;
};
using Spans = std::vector<Span>;

Spans ParseInline(const std::wstring& text);
// Der reine Text (Bilder als Alt-Text in eckigen Klammern).
std::wstring PlainOf(const Spans& spans);

// --- Bloecke --------------------------------------------------------------

enum class BlockKind { Heading, Paragraph, ListItem, Code, Table, Note, Rule };
enum class NoteKind { Note, Tip, Caution, Quote };
enum class Align { Left, Center, Right };

struct Block {
    BlockKind kind = BlockKind::Paragraph;
    int level = 0;          // Ueberschrift: 1..4; Listeneintrag: Tiefe ab 0.
    bool ordered = false;   // Listeneintrag nummeriert.
    int number = 0;         // Nummer eines nummerierten Eintrags.
    NoteKind note = NoteKind::Note;
    Spans spans;            // Ueberschrift, Absatz, Listeneintrag, Hinweis.
    std::vector<std::wstring> code;  // Codeblock: die Zeilen.
    std::wstring codeLanguage;
    std::vector<Align> aligns;       // Tabelle.
    std::vector<std::vector<Spans>> rows;  // Tabelle; rows[0] ist der Kopf.
    std::wstring source;    // die Markdown-Zeilen des Blocks.
};

// --- Themen ---------------------------------------------------------------

struct Topic {
    std::wstring id;        // sprachunabhaengig, z.B. "filter.scoped-groups".
    std::wstring title;
    int level = 1;
    int parent = -1;
    std::vector<int> children;
    std::wstring file;      // Quelldatei, relativ zu docs/help/<Sprache>/.
    bool cheatSheet = false;
    std::vector<Block> blocks;  // blocks[0] ist die Ueberschrift des Themas.
    std::wstring source;        // Markdown des Themas (ohne Unterthemen).
    std::wstring plainText;     // fuer Suche und Klartextanzeige.
};

struct Document {
    std::vector<Topic> topics;
    // Befunde beim Parsen (z.B. Text vor dem ersten Thema).
    std::vector<std::wstring> problems;

    int Find(const std::wstring& id) const;
    // "Filter > Scoped groups" (mit U+203A) - Titel der Vorfahren und des Themas.
    std::wstring PathOf(int topic) const;
    // Das Thema und alle Nachfahren in Dokumentreihenfolge.
    std::vector<int> Subtree(int topic) const;
    std::vector<int> CheatSheets() const;  // Cheat-Sheets (Themen der Ebene ihrer Datei).
};

// Dateien zu einem Text zusammenfuegen - wie der Build-Schritt.
struct SourceFile {
    std::wstring path;  // relativ, mit '/'.
    std::wstring text;
};
std::wstring JoinSources(const std::vector<SourceFile>& files);

// Ersetzt Zeilen "{{generated:<name>}}" durch den Text des Lieferanten (ein
// leerer Text laesst die Zeile stehen - Pruefung meldet sie).
using GeneratedProvider = std::function<std::wstring(const std::wstring& name)>;
std::wstring ExpandGenerated(const std::wstring& text, const GeneratedProvider& provider);

Document Parse(const std::wstring& text);

// --- Ausgabe --------------------------------------------------------------

// Laufzeitbild als RTF-Gruppe "{\pict ...}" (leer = unbekannt).
using RtfPicture = std::function<std::string(const std::wstring& name)>;

struct RtfOptions {
    std::wstring fontFace = L"Segoe UI";
    std::wstring monoFace = L"Consolas";
    int pointSize = 10;           // Grundschrift in Punkt.
    int widthTwips = 9000;        // verfuegbare Breite (Tabellen).
    bool markers = false;         // Link- und Blockmarken fuer die Anzeige.
    bool childLinks = false;      // "In this section:" mit Links auf Unterthemen.
    RtfPicture picture;
};

// Marken (private Zeichen) in der Anzeige: Anfang und Ende eines Links,
// Anfang eines Blocks. Das Fenster sucht sie nach dem Laden, merkt sich die
// Positionen und entfernt sie.
constexpr wchar_t kLinkStart = 0xE000;
constexpr wchar_t kLinkEnd = 0xE001;
constexpr wchar_t kBlockStart = 0xE002;

struct BlockRef {
    int topic = -1;
    int block = -1;  // -1: die Liste der Unterthemen.
};

struct RtfResult {
    std::string rtf;
    std::vector<std::wstring> links;   // Ziele in Reihenfolge der Linkmarken.
    std::vector<BlockRef> blocks;      // Bloecke in Reihenfolge der Blockmarken.
};

RtfResult RenderRtf(const Document& doc, const std::vector<int>& topics, const RtfOptions& options);

// HTML-Dokument (UTF-16; Speichern als UTF-8). `picture` liefert ein
// <img>-Element oder leer (dann der Alt-Text).
using HtmlPicture = std::function<std::wstring(const std::wstring& name, const std::wstring& alt)>;
std::wstring RenderHtml(const Document& doc, const std::vector<int>& topics, const std::wstring& title,
                        const HtmlPicture& picture);
// Nur der Inhalt (ohne <html>/<head>), fuer die Zwischenablage.
std::wstring RenderHtmlFragment(const Document& doc, const std::vector<int>& topics, const HtmlPicture& picture);

// Klartext (Ausweichanzeige ohne RichEdit, Zeilenende "\r\n").
std::wstring RenderPlain(const Document& doc, const std::vector<int>& topics);

// Markdown-Export: die Quelle; Laufzeitbilder als "*[Symbol: Alt-Text]*".
std::wstring RenderMarkdown(const Document& doc, const std::vector<int>& topics);
std::wstring MarkdownOfBlocks(const Document& doc, const std::vector<BlockRef>& blocks);

// --- Suche ----------------------------------------------------------------

struct SearchHit {
    int topic = -1;
    int count = 0;         // Fundstellen in Titel und Text.
    bool inTitle = false;
    std::wstring snippet;  // Ausschnitt um die erste Fundstelle im Text.
};

// Alle Themen mit mindestens einer Fundstelle - Treffer im Titel zuerst,
// dann nach Anzahl, dann in Dokumentreihenfolge. Leer bei ungueltigem
// Ausdruck (`valid` = false).
std::vector<SearchHit> Search(const Document& doc, const FilterEntry& query, const WordBoundaryConfig& boundaries,
                              bool* valid = nullptr);

struct TextRange {
    long start = 0;
    long length = 0;
};
// Fundstellen in einem Text aus Absaetzen (getrennt durch '\r' bzw. '\n').
std::vector<TextRange> FindAll(const std::wstring& text, const FilterEntry& query,
                               const WordBoundaryConfig& boundaries);

// --- Pruefung -------------------------------------------------------------

// Eindeutige Themen-IDs, aufloesbare interne Links, bekannte Laufzeitbilder,
// keine uebrig gebliebenen generierten Einfuegungen, kein HTML ausser <kbd>,
// keine leeren Titel.
std::vector<std::wstring> Validate(const Document& doc, const std::function<bool(const std::wstring&)>& knownPicture);

// Die Namen der Laufzeitbilder (avtail:<Name>), die src/AVTail zeichnen kann.
const std::vector<std::wstring>& PictureNames();
bool IsKnownPicture(const std::wstring& name);

// Base64 (HTML-Export der Laufzeitbilder als data:-URI).
std::wstring Base64(const std::string& bytes);

}  // namespace avtail::help
