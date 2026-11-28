#pragma once

#include <string>
#include <string_view>

#include "ConfigTree.h"

namespace avtail::cfg {

// TOML 1.0 ([15] "Format") - Writer und Reader des Zwischenmodells.
//
// Writer (eigene Implementierung, da TOML-Bibliotheken keine Kommentare
// schreiben): `root` ist eine Tabelle. Je Tabelle zuerst die einfachen
// Werte (auch kompakte Listen von Tabellen und kompakte Tabellen), dann die
// Untertabellen ([a.b]), dann die Listen von Tabellen ([[a.b]]). Strings
// mit "\" oder '"' (und ohne "'" und Steuerzeichen) werden in einfachen
// Anfuehrungszeichen geschrieben - unescaped, z.B. regulaere Ausdruecke -
// alle anderen in doppelten. Ergebnis: UTF-8 ohne BOM, Zeilenende "\n".
std::string WriteToml(const Node& root);

// Reader (toml++): `root` erhaelt die Tabelle der Datei mit Positionen.
// false bei einem Syntaxfehler: `error` mit Beschreibung, Zeile und Spalte.
struct ReadError {
    std::wstring message;
    Position position;
};
bool ReadToml(std::string_view utf8, Node& root, ReadError& error);

// Version der eingebundenen TOML-Bibliothek (toml++), fuer den About-Dialog.
std::wstring TomlLibraryVersion();

}  // namespace avtail::cfg
