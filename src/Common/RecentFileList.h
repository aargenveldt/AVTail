#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace avtail {

// Die Liste der zuletzt geoeffneten Dateien ([12] GUI, Phase 1, "Open
// Recent Files") - nur die Listenlogik, ohne Persistenz (die liegt beim
// Aufrufer, heute in der Registry - siehe RecentFilesRegistry in AVTail).
//
// Reihenfolge: zuletzt geoeffnete Datei zuerst. Jeder Pfad hoechstens
// einmal (Vergleich ohne Gross-/Kleinschreibung, wie Windows-Pfade). Die
// Liste haelt hoechstens `capacity` Eintraege, aeltere fallen hinten heraus.
//
// Nicht mehr existierende Dateien bleiben bewusst in der Liste ([12]-
// Rueckfrage 7) - sie werden nur bei der Anzeige ausgeblendet; ein gerade
// nicht erreichbares Netzlaufwerk soll seine Eintraege nicht verlieren.
class RecentFileList {
public:
    explicit RecentFileList(std::size_t capacity);

    // Setzt `path` an die erste Stelle (verschiebt ihn, falls schon
    // enthalten) und kuerzt auf die Kapazitaet.
    void Add(const std::wstring& path);

    // Ersetzt den Inhalt (z.B. aus der Registry geladen) - Duplikate und
    // leere Eintraege werden verworfen, gekuerzt wird auf die Kapazitaet.
    void Assign(const std::vector<std::wstring>& paths);

    const std::vector<std::wstring>& Items() const { return items_; }
    std::size_t Capacity() const { return capacity_; }
    // Neue Kapazitaet ([14] Konfigurationsoption); kuerzt sofort.
    void SetCapacity(std::size_t capacity);

private:
    std::size_t capacity_;
    std::vector<std::wstring> items_;
};

// Windows-Pfadvergleich: ordinal, ohne Gross-/Kleinschreibung.
bool SamePath(const std::wstring& a, const std::wstring& b);

}  // namespace avtail
