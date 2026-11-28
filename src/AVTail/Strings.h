#pragma once

#include <windows.h>

#include <string>

namespace avtail {

// Alle fuer den Benutzer sichtbaren Texte kommen aus der STRINGTABLE in
// resources/AVTail.rc (docs/Decisions.md #24): dort liegt heute nur die
// englische Fassung, als LANG_NEUTRAL - damit ist sie zugleich der
// Fallback fuer jede spaeter hinzukommende, aber unvollstaendige oder
// unbekannte Sprache. Logmeldungen sind immer englisch und kommen nicht
// aus der Ressource (requirements/[08]).
std::wstring LoadStr(UINT id);

// LoadStr(id) als printf-Format mit genau einem %ls-Platzhalter.
std::wstring FormatStr(UINT id, const std::wstring& argument);

}  // namespace avtail
