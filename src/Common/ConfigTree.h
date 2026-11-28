#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace avtail::cfg {

// Formatneutrales Zwischenmodell fuer Export und Import der Konfiguration
// ([15] "Erweiterbarkeit um weitere Formate"): ein Baum aus Tabellen, Listen
// und typisierten Werten, jeweils mit optionalem Kommentar. Die Zuordnung
// der AVTail-Daten (ConfigExchange.*) arbeitet nur mit diesem Modell; je
// Dateiformat gibt es einen Writer und einen Reader (TomlFormat.*).

enum class NodeType { Table, Array, String, Integer, Float, Boolean, DateTime };

// Position in der gelesenen Datei (1-basiert); 0 = unbekannt bzw. erzeugt.
struct Position {
    int line = 0;
    int column = 0;
};

struct Node {
    NodeType type = NodeType::Table;
    // Name, wenn der Knoten Mitglied einer Tabelle ist.
    std::wstring key;
    std::wstring text;  // String; DateTime/Float als Text (RFC 3339 bzw. Zahl).
    std::int64_t integer = 0;
    bool boolean = false;
    // Table: Mitglieder in Reihenfolge (Writer: so geschrieben; Reader: wie
    // vom Format geliefert). Array: die Elemente.
    std::vector<Node> children;
    // Nur fuer den Writer: Kommentar vor dem Element (Zeilen durch "\n"
    // getrennt). Der Reader liefert keine Kommentare ([15]).
    std::wstring comment;
    // Nur fuer den Writer: eine Liste von Tabellen als mehrzeilige Liste
    // einzeiliger Inline-Tabellen bzw. eine Tabelle als Inline-Tabelle.
    bool compact = false;
    Position position;

    static Node Table();
    static Node Array();
    static Node String(std::wstring value);
    static Node Integer(std::int64_t value);
    static Node Boolean(bool value);
    static Node DateTime(std::wstring value);

    bool IsTable() const { return type == NodeType::Table; }
    bool IsArray() const { return type == NodeType::Array; }
    // Liste, deren Elemente (mindestens eines) alle Tabellen sind.
    bool IsArrayOfTables() const;

    // Tabelle: haengt ein Mitglied an und liefert es.
    Node& Add(const std::wstring& name, Node value);
    // Liste: haengt ein Element an und liefert es.
    Node& Append(Node value);
    // Tabelle: Mitglied `name` (gross/klein beachtet) bzw. nullptr.
    const Node* Find(const std::wstring& name) const;
    Node* Find(const std::wstring& name);

    // Fuer Meldungen: "string", "integer", "table", ...
    const wchar_t* TypeName() const;
};

std::string WideToUtf8(std::wstring_view text);
// Ungueltige Sequenzen werden zu U+FFFD.
std::wstring Utf8ToWide(std::string_view text);

}  // namespace avtail::cfg
