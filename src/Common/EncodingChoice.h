#pragma once

#include <optional>
#include <string>

#include "TextDecoder.h"

namespace avtail {

// Auswahl der Kodierung in der Symbolleiste ([12] GUI, Phase 4;
// docs/Decisions.md #27) - reine Logik ohne Fensterbezug, damit sie in
// AVTailSmokeTests geprueft werden kann.
//
// Eintraege laut [12]: Auto, (Default), ASCII, ANSI, UTF8, Unicode (UTF-16
// LE), Unicode BigEndian - "Default" entfaellt, solange der konfigurierte
// Standard selbst "Auto" ist (heute immer, es gibt noch keine
// Konfigurationsschicht). Zusaetzlich kann eine Codepage-Nummer eingegeben
// werden.
struct EncodingChoice {
    enum class Kind { Auto, Ascii, Ansi, Utf8, Utf16LE, Utf16BE, CodePage };
    Kind kind = Kind::Auto;
    unsigned int codePage = 0;  // nur fuer Kind::CodePage.

    bool operator==(const EncodingChoice& other) const {
        return kind == other.kind && (kind != Kind::CodePage || codePage == other.codePage);
    }
    bool operator!=(const EncodingChoice& other) const { return !(*this == other); }
};

// Text eines Eintrags bzw. der Anzeige im Eingabefeld: "Auto", "ASCII",
// "ANSI", "UTF8", "Unicode", "Unicode BigEndian" - eine Codepage als Zahl.
std::wstring EncodingChoiceLabel(const EncodingChoice& choice);

// Wertet eine Eingabe aus: einer der Eintragstexte (ohne Gross-/Klein-
// schreibung; "Auto (...)" - die Anzeige mit erkannter Kodierung - gilt als
// "Auto") oder eine Codepage-Nummer 1..65535. Nummern, fuer die es einen
// eigenen Eintrag gibt, werden auf diesen abgebildet (65001 -> UTF8, 1200 ->
// Unicode, 1201 -> Unicode BigEndian, 20127 -> ASCII). Ob es eine Codepage
// auf diesem System gibt, prueft der Aufrufer (IsValidCodePage()).
// std::nullopt bei ungueltiger Eingabe.
std::optional<EncodingChoice> ParseEncodingChoice(const std::wstring& text);

// Parameter fuer FileViewManager::SetEncodingOverride(). false fuer Auto
// (dann SetEncodingAuto()).
bool ToDecoderEncoding(const EncodingChoice& choice, Encoding& encoding, unsigned int& ansiCodePage);

// Kurzname einer tatsaechlich verwendeten Kodierung, z.B. fuer "Auto
// (UTF-8)": "UTF-8", "UTF-16 LE", "UTF-16 BE", "UTF-32 LE", "UTF-32 BE",
// "ANSI" (Systemcodepage) bzw. "CP 1252"/"ASCII" fuer eine bestimmte.
std::wstring EncodingShortName(Encoding encoding, unsigned int ansiCodePage);

}  // namespace avtail
