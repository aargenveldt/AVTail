#pragma once

#include <string>

namespace avtail {

// Absturz-Diagnose (requirements/[08] "Inhalt der Meldungen"): Bei einer
// unbehandelten Ausnahme, std::terminate, einem Pure-Call oder einem
// ungueltigen CRT-Parameter schreibt AVTail eine ERR-Zeile ins Log und legt
// einen Minidump neben der Logdatei ab ("AVTail-<PID>-<Zeit>.dmp").
// Nur aufrufen, wenn das Logging laeuft; logPath = Pfad der Logdatei.
void InstallCrashHandler(const std::wstring& logPath);
// [14] Logging\CrashDump: aus = nur die ERR-Zeile, kein Minidump.
void SetCrashDumpEnabled(bool enabled);

}  // namespace avtail
