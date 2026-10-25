# Fix dropped leading char / spurious blank line on file re-save

## Session Summary — AVTail (Worktree `D:\dev\AVTail\.claude\worktrees\reverent-taussig-ee5859`)

**Ausgangspunkt:** In der Highlighting-Session ([09]) gemeldeter Anzeigefehler: Eine verfolgte Datei wurde mehrfach in einem Texteditor ergänzt und gespeichert; danach fehlte in AVTail wiederholt das erste Zeichen einer neuen Zeile, bzw. eine zusätzliche Leerzeile verschob alle folgenden Zeilen. Die Session wurde über die dort vorgeschlagene Aufgabe gestartet, mit einem vorbereiteten Untersuchungs-Prompt (Symptom, bereits reproduzierte Event-Folge `TruncatedInPlace`/`Appended`, Vorgehensplan).

**Hinweis Arbeitsumgebung:** Eine über eine vorgeschlagene Aufgabe gestartete Session arbeitet in einem eigenen Git-Worktree auf eigenem Branch (`claude/reverent-taussig-ee5859`), nicht im Haupt-Checkout auf `master`. Der Commit war deshalb zunächst im Haupt-Checkout nicht sichtbar – das sorgte für eine Rückfrage.

### Ursache

- Der verwendete Editor ist **Notepad++**; er speichert per **In-Place-Truncate+Rewrite** (`CREATE_ALWAYS` auf denselben Pfad), nicht per Rename-Ersetzen. Die im Prompt offene Gegenprobe mit Rename-Ersetzen (`MoveFileExW` → `ERROR_ACCESS_DENIED`) ist für dieses Symptom daher nicht relevant.
- `FileWatchHandler::HandleSizeChanged()` erkannte eine Kürzung ausschließlich über `newSize <= previousFileSize_`. Läuft Truncate+Rewrite innerhalb eines einzigen Poll-Intervalls ab und ist die Datei danach größer als vorher (Normalfall: Zeilen hinzugefügt), bleibt der Schrumpf unsichtbar – das Ereignis wird als gewöhnliches `Appended` gemeldet. `FileViewManager` setzt seinen `StreamingTextDecoder` aber nur bei `Loaded`/`Rotated`/`TruncatedInPlace` zurück → der Decoder arbeitet mit veralteter Offset-Buchführung weiter.
- Per Analyse nachgewiesen: Die Überlappungs-/Skip-Arithmetik in `StreamingTextDecoder::Feed()` ist für jeden **monotonen** Schreibvorgang korrekt, unabhängig vom Poll-Timing. Der Fehler liegt allein in der **Klassifikation** in `FileWatchHandler`.

### Umgesetzt (1 Commit)

**`efceac7` – Fix stale line display on in-place truncate+rewrite races.**
- Neu `FileWatchHandler::PreviousFollowWindowStillMatches()`: Bevor ein Größenanstieg als Wachstum gilt, wird der Byte-Bereich des zuletzt veröffentlichten Follow-Fensters frisch gelesen und verglichen. Bei Abweichung (oder nicht mehr vollständig lesbar) → Behandlung wie ein beobachteter Schrumpf über das neu herausgezogene `FireTruncatedInPlace()`. Kosten: ein Re-Read von bis zu `followWindowSize` Bytes, nur bei tatsächlichem Wachstum.
- Kommentar zu `FileChangeKind::TruncatedInPlace` verallgemeinert ("Inhalt an bekannten Offsets stimmt nicht mehr").
- Neuer Smoke-Test `RunTruncateRewriteRaceSmokeTest`: echter Poll-Thread (5 ms), echte Datei-I/O, 60 Speicherzyklen, jeweils in zwei `WriteFile`-Aufrufe mit versetztem Sleep geteilt, teils mit Änderung einer früheren Zeile. Vor dem Fix zuverlässig rot, danach in 10+ Läufen grün; gesamte Suite grün auf x64 und x86-win7.
- Dokumentiert in `docs/Decisions.md` §19 (inkl. zweier nicht ursächlicher, aber notierter Nebenfragen: Rename-Ersetzen-`ACCESS_DENIED` ungeklärt; separater, potenziell racy Kodierungs-Probe-Read bei `TruncatedInPlace`/`Rotated`).

### Abschluss

- Auf Wunsch per Fast-Forward nach `master` gemergt und nach `origin/master` gepusht (`2a74b17` → `efceac7`, 6 Commits inkl. der Highlighting-Commits aus [09]).
- Der Worktree-Branch `claude/reverent-taussig-ee5859` existiert lokal weiterhin (vollständig in `master` enthalten).
