# AVTail

**English** | [Deutsch](README.de.md)

**AVTail** ("Aargenveldt's Visual Tail") is a lightweight Windows desktop viewer for following ("tailing") and searching text files, especially log files. It shows the end of a file live, scrolls through files of any size without loading them completely, highlights lines and words by rules, and filters matching lines into a separate hit view.

- **Follow Tail** – new lines appear as soon as they are written; rollover, truncation and deleted files are handled.
- **Large files** – only the visible part is read; the scroll bar represents the file size, so jumping into a multi-gigabyte file is instant.
- **Highlighting** – rules with colors, fonts and priorities, for whole lines or single matches (plain text or PCRE2 regular expressions).
- **Filter** – search the whole file and/or the lines arriving later; lists of expressions and *scoped groups* (trigger → elements → terminator); columns for line number, time and regex groups; save or spool the results to a file.
- **Find**, **edit mode** (select and copy parts of a line), **copy with highlighting** (HTML for Word, Outlook, Teams).
- **Configuration sets** – highlighting rules, filter favorites and display settings, chosen automatically by file name.
- **Fast Open** – open a named group of files (wildcards, date macros) with one command.
- **Two views** side by side, each with its own tabs.
- **Built-in help** (<kbd>F1</kbd>, context help) and cheat sheets.

AVTail is a single EXE without installation and without a runtime to install. It runs on Windows 7 SP1 and later (x86) and on current Windows versions (x64).

---

## Contents

1. [Download and requirements](#download-and-requirements)
2. [Starting AVTail](#starting-avtail)
3. [Using AVTail](#using-avtail)
4. [Configuration and diagnostic logging](#configuration-and-diagnostic-logging)
5. [License](#license)
6. [Version history](#version-history)
7. [For developers](#for-developers)

---

## Download and requirements

| Build | Runs on |
|---|---|
| `AVTail-x64.exe` | 64-bit Windows 10 / 11 |
| `AVTail-x86.exe` | Windows 7 SP1 and later (32 and 64 bit) |

Download the EXE from the [releases page](https://github.com/aargenveldt/AVTail/releases) and start it – there is no installer. Settings are stored in the registry under `HKEY_CURRENT_USER\Software\Aargenveldt\AVTail` or, if you prefer, in a TOML file next to the EXE (see [Configuration](#configuration-and-diagnostic-logging)).

The releases are not signed by a certification authority, so Windows SmartScreen shows "Unknown publisher". Each release instead comes with `SHA256SUMS.txt` and an SSH signature `SHA256SUMS.txt.sig`, with which you can check that the files are unchanged:

```powershell
# in the folder with the downloaded files; allowed_signers is in tools/release-signing/ of this repository
cmd /c "ssh-keygen -Y verify -f allowed_signers -I aargenveldt -n avtail-release -s SHA256SUMS.txt.sig < SHA256SUMS.txt"
Get-FileHash -Algorithm SHA256 AVTail-x64.exe   # compare with the line in SHA256SUMS.txt
```

In a clone of the repository, `.\tools\Verify-Release.ps1 -Path <release folder>` does all checks at once (signature, every checksum and, where present, the Authenticode signature of the EXEs). On Linux/macOS: `ssh-keygen -Y verify …` as above and `sha256sum -c SHA256SUMS.txt`.

The EXEs are built by the GitHub workflow of this repository, which records a build provenance attestation. With the [GitHub CLI](https://cli.github.com/), `gh attestation verify AVTail-x64.exe -R aargenveldt/AVTail` confirms that a downloaded EXE was built there from the tagged source.

---

## Starting AVTail

```bat
AVTail.exe [options] [files or patterns ...]
```

- Every file opens in its own tab. Wildcards are expanded by AVTail: `*`, `?`, `[abc]`, `[!a]` and `**` across folders (`D:\logs\**\error*.log`).
- `2:C:\logs\*.log` opens the files in the second view.
- `--fast-open=<group>` opens the files of a Fast Open group.
- `--log`, `--log-level=Dbg` switch on the diagnostic log for this run.
- `--config-file=<file>` uses a TOML configuration file instead of the registry.
- Parameters may also start with `/` (`/log-level:Dbg`).

`AVTail --help` writes the complete overview to the console, `AVTail --help-panel` shows it in a window. Without arguments AVTail starts with an empty window; files can then be opened with **File › Open...**, **File › Open Recent Files**, **File › Fast Open** or by drag and drop from the Explorer.

---

## Using AVTail

The complete user documentation is the built-in help: **Help › Contents** or <kbd>F1</kbd> (context help for the focused area; <kbd>Shift+F1</kbd> and a click on any element shows its topic). The same text is in this repository as Markdown:

| Chapter | English | Deutsch |
|---|---|---|
| Overview, getting started, window layout | [10-overview](docs/help/en/10-overview.md) | [10-overview](docs/help/de/10-overview.md) |
| Opening files, Fast Open, command line | [20-files](docs/help/en/20-files.md) | [20-files](docs/help/de/20-files.md) |
| Views, navigation, Follow Tail, find, copy | [30-views](docs/help/en/30-views.md) | [30-views](docs/help/de/30-views.md) |
| Highlighting | [40-highlighting](docs/help/en/40-highlighting.md) | [40-highlighting](docs/help/de/40-highlighting.md) |
| Filter and search, groups, scoped groups | [50-filter](docs/help/en/50-filter.md) | [50-filter](docs/help/de/50-filter.md) |
| Favorites | [60-favorites](docs/help/en/60-favorites.md) | [60-favorites](docs/help/de/60-favorites.md) |
| Configuration sets | [70-config-sets](docs/help/en/70-config-sets.md) | [70-config-sets](docs/help/de/70-config-sets.md) |
| Options, export/import, where the configuration is stored | [80-options](docs/help/en/80-options.md) | [80-options](docs/help/de/80-options.md) |
| Using the help | [85-help](docs/help/en/85-help.md) | [85-help](docs/help/de/85-help.md) |
| Troubleshooting, dialogs, about | [90-troubleshooting](docs/help/en/90-troubleshooting.md) | [90-troubleshooting](docs/help/de/90-troubleshooting.md) |

Cheat sheets (in AVTail: **Help › Cheat Sheets**):

| Cheat sheet | English | Deutsch |
|---|---|---|
| Command line | [10-command-line](docs/help/en/cheatsheets/10-command-line.md) | [10-command-line](docs/help/de/cheatsheets/10-command-line.md) |
| Keyboard and mouse | [20-keyboard](docs/help/en/cheatsheets/20-keyboard.md) | [20-keyboard](docs/help/de/cheatsheets/20-keyboard.md) |
| Regular expressions | [30-regex](docs/help/en/cheatsheets/30-regex.md) | [30-regex](docs/help/de/cheatsheets/30-regex.md) |
| Globbing | [40-globbing](docs/help/en/cheatsheets/40-globbing.md) | [40-globbing](docs/help/de/cheatsheets/40-globbing.md) |
| Filter area symbols | [50-filter-symbols](docs/help/en/cheatsheets/50-filter-symbols.md) | [50-filter-symbols](docs/help/de/cheatsheets/50-filter-symbols.md) |
| Scoped groups | [60-scoped-groups](docs/help/en/cheatsheets/60-scoped-groups.md) | [60-scoped-groups](docs/help/de/cheatsheets/60-scoped-groups.md) |

> **Note:** The files are written for AVTail's help window. On GitHub and in other Markdown viewers the text reads fine, but a few things only work inside AVTail: links between topics (`#topic.id`), the topic IDs shown in headings (`{#…}`), the symbols drawn by AVTail (`avtail:…`) and the generated command-line table of the cheat sheet. The German version is not yet built into AVTail; the program shows the English help.

### Quick start

1. Open a file: **File › Open...** (<kbd>Ctrl+O</kbd>), drag it onto the window, or pass it on the command line. With **Follow Tail** on, the view stays at the end of the file and shows new lines.
2. Scroll up or click a line to look at older content – following pauses (amber mark on the tab). <kbd>Ctrl+End</kbd> resumes it.
3. Filter: <kbd>Shift+F8</kbd> puts the cursor into the filter input; type a text or a regular expression (<kbd>Alt+R</kbd> / <kbd>Alt+T</kbd> switch between regex and plain text) and press <kbd>Enter</kbd>. The hits appear in the hit view below; <kbd>F7</kbd> also filters the lines arriving later.
4. Highlight: <kbd>Ctrl+H</kbd> opens the highlighting rules, e.g. red background for lines containing `ERROR`.
5. Find a single occurrence: <kbd>Ctrl+F</kbd>, then <kbd>F3</kbd> / <kbd>Shift+F3</kbd>.
6. Settings: **Tools › Options...**; highlighting rules, favorites and display per kind of file: **View › Configuration Sets...** (<kbd>Ctrl+Shift+K</kbd>).

### The most important keys

| Key | Function |
|---|---|
| <kbd>Ctrl+O</kbd>, <kbd>Ctrl+W</kbd> | open file, close tab |
| <kbd>Ctrl+Tab</kbd> / <kbd>Ctrl+Shift+Tab</kbd> | next / previous tab |
| <kbd>Ctrl+T</kbd> | Follow Tail on / off |
| <kbd>Ctrl+Home</kbd> / <kbd>Ctrl+End</kbd> | start / end of the file (end resumes following) |
| <kbd>Alt+Z</kbd> | word wrap |
| <kbd>Ctrl+C</kbd> / <kbd>Ctrl+Shift+C</kbd> | copy the selected lines / with highlighting as HTML |
| <kbd>F2</kbd>, double click | edit mode: select and copy parts of a line |
| <kbd>Ctrl+F</kbd>, <kbd>F3</kbd>, <kbd>Ctrl+G</kbd> | find, find next, goto line |
| <kbd>F8</kbd> / <kbd>Shift+F8</kbd> | show / hide the filter area, filter input |
| <kbd>F9</kbd>, <kbd>Ctrl+F9</kbd>, <kbd>Shift+F9</kbd> | start, pause/resume, stop the filter |
| <kbd>F7</kbd> | Filter Tail (also filter new lines) |
| <kbd>F6</kbd> | switch between main view and hit view |
| <kbd>Ctrl+E</kbd>, <kbd>Ctrl+D</kbd> | edit the filter input as a group, add it to the favorites |
| <kbd>Ctrl+H</kbd>, <kbd>Ctrl+Shift+D</kbd>, <kbd>Ctrl+Shift+K</kbd> | highlighting rules, favorites, configuration sets |
| <kbd>F1</kbd> / <kbd>Shift+F1</kbd> | context help / help mode |

All keys: [keyboard cheat sheet](docs/help/en/cheatsheets/20-keyboard.md).

---

## Configuration and diagnostic logging

- **Options:** **Tools › Options...** – searchable, with a description and a reset for every option.
- **Storage:** registry (`HKCU\Software\Aargenveldt\AVTail`) by default; **Tools › Configuration from File...** or `--config-file=<file>` uses a TOML file instead (e.g. for a portable setup). **Tools › Export / Import Configuration...** transfers all or parts of the configuration.
- **Diagnostic log:** for problems that are hard to reproduce, start AVTail with `--log-level=Dbg` (or switch it on in the options, page Diagnostic Logging) and reproduce the problem. Default file: `%LOCALAPPDATA%\Aargenveldt\AVTail\AVTail.log`. The log never contains the content of the displayed files; a crash dump written after a crash may, however, contain fragments of it – keep this in mind before passing it on.

Details: [Options](docs/help/en/80-options.md), [Troubleshooting](docs/help/en/90-troubleshooting.md).

---

## License

AVTail is free software under the [MIT License](LICENSE): anyone may use, copy, change and pass it on – also in forks and modified versions – as long as the copyright notice and the license text are kept. The copyright notice names the author and links to this repository:

```
Copyright (c) 2026-2027 aargenveldt (https://github.com/aargenveldt/AVTail)
```

AVTail contains third-party components under their own licenses: [PCRE2](https://github.com/PCRE2Project/pcre2) (regular expressions, BSD-3-Clause with PCRE2 exception), [toml++](https://github.com/marzer/tomlplusplus) (configuration files, MIT) and toolbar symbols from the [Fugue Icons](https://p.yusukekamiyamane.com/) by Yusuke Kamiyamane (CC BY 3.0). AVTail's license and the third-party license texts are embedded in the EXE (**Help › Licenses...**, button Licenses... in the About dialog); every release contains `LICENSE` and `THIRD-PARTY-NOTICES.txt`.

---

## Version history

Newest first. Versions with a link were published as a [release](https://github.com/aargenveldt/AVTail/releases); the others are contained in the next release.

### 1.9.1 – 2027-01-02
- Updated library: **toml++ 3.5.3** (was 3.5.2), vcpkg baseline `358e9ec`. PCRE2 stays at 10.50.
- The About dialog shows the years 2026-2027.

### 1.9.0 – 2026-12-29
- **Toolbar:** **Word Wrap** and **Special Characters** (¶) are now shown by default, as symbols to the left of the font size buttons. A toolbar you have configured yourself stays as it is.
- Clearer symbols: a bolder, centered ¶, and a plus and minus instead of the small triangles on the font size buttons.
- **Filter header:** whether a button shows a symbol, text or both can now be set for each button. The previous common setting is taken over.
- New button **Word Wrap** in the filter header for the word wrap of the filter results.
- Filter results: a little space above the first line.
- Fix: with "Text only", **Filter Tail** and **Follow** still showed a symbol.

### 1.8.4 – 2026-12-29
- Updated library: **toml++ 3.5.2** (was 3.5.1), vcpkg baseline `2d936b0`. PCRE2 stays at 10.50.

### 1.8.3 – 2026-12-19
- Fix: **AVTail-x86.exe** did not start on Windows 7. The static C++ runtime of the MSVC toolset (since Visual Studio 2026) imports `GetSystemTimePreciseAsFileTime`, which only exists from Windows 8 on. The x86 build now looks the function up at runtime and falls back to `GetSystemTimeAsFileTime` on Windows 7. Affected were all x86 builds since 1.0.0.
- The x86 build now fails if `AVTail.exe` imports a known Windows 8+ function or asks for a newer Windows version than 7 in its header.

### 1.8.2 – 2026-12-19
- Updated libraries: **PCRE2 10.50** (was 10.47) and **toml++ 3.5.1** (was 3.4.0), vcpkg baseline `27c5bb0`.
- The third-party notices now also contain the licence of sljit, the JIT compiler of PCRE2.

### 1.8.1 – 2026-12-19
- The About dialog shows a section **Build information**: versions of the MSVC toolset (compiler and static C/C++ runtime), PCRE2 and toml++, and the vcpkg baseline. The release notes list the same.
- A monthly GitHub workflow reports new versions of PCRE2 and toml++ in an issue.

### 1.8.0 – 2026-12-19
- **Real tab stops:** a tab now reaches to the next tab stop, so tab separated columns line up. New option **Tabs** (tab stops, the default, or fixed width as before); **Tab width** is the distance between the stops.

### 1.7.0 – 2026-12-19
- The **columns of the filter view** (regex groups, time) show control characters like the text.

### 1.6.0 – 2026-12-19
- **Line end markers** also in the filter view.
- Fix: an empty hit line was shown as "[Zeile nicht lesbar]".

### 1.5.0 – 2026-12-19
- **Line end markers:** optionally shows behind each line how it ended in the file (CR LF, LF or CR); the markers are not selected or copied.

### 1.4.0 – 2026-12-19
- The display of **special characters** can be set per configuration set (page Display).

### 1.3.0 – 2026-12-19
- **Control characters made visible:** control characters (ESC, STX, NUL …) and invisible Unicode characters (bidi controls, zero width characters, BOM …) are shown as small abbreviation boxes or as a replacement character; the text itself is unchanged. Optional orange arrows for tabs. **View › Special Characters** per tab, optional toolbar button.

### 1.2.0 – 2026-12-19
- Fix: tab characters had no width; they are now as wide as **Tab width** spaces (new option, default 4).

### [1.1.1](https://github.com/aargenveldt/AVTail/releases/tag/v1.1.1) – 2026-12-14
- The About dialog shows the architecture of the build (x64, x86, ARM64).

### 1.1.0 – 2026-12-14
- Filter view: **Copy Cell** in the context menu copies a single cell of the line number, time or group columns.

### 1.0.2 – 2026-12-14
- Fix: Follow Tail ended on its own with fast-growing logs; trimming the follow buffer no longer freezes the window.

### 1.0.1 – 2026-12-14
- Fix: a lowercase "p" could not be typed in any input field.

### 1.0.0 – 2026-12-12
- First complete version (V1).

---

## For developers

The development documents (requirements, decisions, to-dos) are written in **German**.

### Documents and their roles

| Document | Role | Status |
|---|---|---|
| `README.md`, `README.de.md` | Entry point for users and developers | maintained |
| [`LICENSE`](LICENSE) | AVTail's license (MIT); embedded in the EXE and shipped with every release | fixed |
| [`docs/help/<language>/`](docs/help/en/) | User help and cheat sheets (Markdown subset, [23]); `en` is joined at build time and embedded in the EXE, `de` is not built in yet | **maintained with every feature** – a new command, dialog or toolbar item needs a help topic and its entry in `src/AVTail/HelpContextTable.h`; the smoke test `[HelpContent]` checks this (for `en`) |
| [`requirements/[00] Prämissen.md`](requirements/) | Global requirements: single EXE, target platforms, resource usage, handling of monitored files, configurability | **binding**, presupposed by all other requirement documents |
| `requirements/[01]` … `[23]`, `[A1]` | Requirement documents per component or feature (see below) | **binding** for the *what* |
| [`docs/Decisions.md`](docs/Decisions.md) | Architecture and technology decisions with reasons, rejected alternatives, pitfalls, implementation status and open points; numbered sections, updated (not only extended) when a decision is revised | **binding** for the *how/why* |
| [`docs/Tastenbelegung.md`](docs/Tastenbelegung.md) | Complete list of all keys, shortcuts and mouse actions | **kept current** – every change to a key or mouse action updates it in the same commit |
| [`docs/ToDo.md`](docs/ToDo.md) | Deferred work and the full list of configuration candidates | maintained |
| `docs/GUI-Baseline.md`, `docs/Konfigurationsgruppen.md` | Inventory of the main window before the GUI phases; groups of the options dialog ([14]) | historical / reference |
| [`requirements/_summaries/`](requirements/_summaries/) | Summaries of earlier work sessions, frozen at the end of each session | **historical**, not binding |
| Source comments | The *what* of a class/method and local reasons; refer to the sections of `docs/Decisions.md` | maintained |

The requirement documents:

| File | Content |
|---|---|
| `[00] Prämissen` | Global constraints (see above) |
| `[01] AVTail - Beschreibung` | Functional overall description (target picture) |
| `[02] Datei-Zugriff und Änderungsüberwachung` | Sliding file window, detection of growth/truncation/rotation, background polling |
| `[03] Text-Dekodierung` | Encoding detection, line-ending modes, raw bytes to text lines |
| `[04] FileView-Managementebene` | Layer between file monitoring/decoding and display, event model |
| `[05] Textanzeige-Steuerelement` | The custom display control (rendering, operation, automatic/manual mode) |
| `[06] Manuelle Navigation und dateigrößenorientierter Rollbalken` | Navigation buffer, scroll bar based on the file size |
| `[07] Robustheit bei Extremfällen und Ressourcengrenzen` | Extremely long lines, hard memory limits, status values |
| `[08] Diagnose-Logging` | Diagnostic log file |
| `[09] Testdatengenerator` | Command-line tool `TestDataGenerator` for test files |
| `[10] AVTail - Text Highlighting` | Highlighting rules, priorities, style layering |
| `[11] AVTail - Zeilen Filterung` | Filter modes (Current File / Tail / both), result list, hit view |
| `[12] GUI (in Phasen)` | The GUI, built in phases (tabs, menus, toolbar, dialogs) |
| `[13] Fast Open, Wildcard und Logging Argumente` | Fast Open groups, wildcards, macros, logging parameters |
| `[14] Konfigurationsmöglichkeiten und Konfigurationsdialog` | Options dialog and configurable values |
| `[15] Export und Import von Konfigurationen` | TOML export/import, configuration file |
| `[16] Filteransicht - Spalten, …` | Columns of the hit view: line number, time, regex groups |
| `[17] Zweite Ansicht` | Second view side by side |
| `[18] Textexport der Filteransicht` | Save and spool the filter results |
| `[19] Intermezzo` | Smaller items (e.g. `--help`, `--help-panel`) |
| `[20] Filtergruppen` | Lists of expressions and scoped groups, group editing dialog |
| `[21] Optimierung Filterengine` | Measurements and optimization of the filter engine |
| `[22] Find Text` | Find in the main view and the hit view |
| `[23] Hilfe und Cheat-Sheets` | Help window, context help, cheat sheets |
| `[A1] Konfigurationen für angezeigte Dateien` | Configuration sets for displayed files |

### Directory layout

```
AVTail/
├─ CMakeLists.txt          Root build (C++20, static CRT, output to build/<preset>/bin, version)
├─ LICENSE                AVTail's license (MIT)
├─ CMakePresets.json       Configure/build presets (see below)
├─ vcpkg.json              Dependencies (pcre2, tomlplusplus) in vcpkg manifest mode, with builtin-baseline
├─ docs/                   Decisions.md, Tastenbelegung.md, ToDo.md, help/<language>/ (user help, [23])
├─ requirements/           Requirement documents, _summaries/ (session summaries)
├─ cmake/                  Build scripts: local-trace check of the release EXE, joining the help,
│                          THIRD-PARTY-NOTICES.txt
├─ third_party/            licenses/ (license texts of the components), fugue-icons/ (toolbar symbol sources)
├─ tools/                  Sign-Release.ps1, Verify-Release.ps1, release-signing/ (public keys),
│                          make_icon.py, make_toolbar_icons.py
└─ src/
   ├─ Common/              Shared logic without HWND: file window, file monitoring, decoding,
   │                       management layer, highlighting, filter engine, help document, smoke tests
   ├─ AVTail/              The Windows application: main window, display controls, dialogs,
   │                       resources/ (manifest, .rc, icons, version template)
   ├─ AVTailSmokeTests/    Console test runner for the smoke tests
   └─ TestDataGenerator/   Stand-alone tool for generating test files
```

Not versioned (see `.gitignore`): `build/`, `out/`, `.vs/`, `vcpkg_installed/`, `dist/`, `CMakeUserPresets.json`.

### Setting up the development environment

Required: **Visual Studio 2022 (17.6 or later) or Visual Studio 2026** (Community is enough). CMake, Ninja and vcpkg come with Visual Studio; no separate download is needed.

1. Workload **"Desktop development with C++"** in the Visual Studio Installer.
2. In the individual components of this workload make sure these are selected:
   - **MSVC build tools for x64/x86** (current version) – contains both target architectures.
   - **Windows SDK** (Windows 11 SDK, current version).
   - **C++ CMake tools for Windows** – provides CMake (≥ 3.23 required) and Ninja.
   - **vcpkg package manager** – the vcpkg instance bundled with Visual Studio.
3. **Git for Windows** – for cloning; vcpkg also fetches its package definitions via Git on the first configure.
4. **Internet access on the first configure:** vcpkg downloads and builds the dependencies once; afterwards they are taken from the vcpkg binary cache (`%LOCALAPPDATA%\vcpkg\archives`), and further configure runs – also in new clones – take seconds.

Python is **not** needed for the build (only for regenerating icons, see [Tools](#tools)).

**How do the presets find vcpkg?** `CMakePresets.json` sets the toolchain to `$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake`, so `VCPKG_ROOT` must be set when configuring:

- **In Visual Studio** it is set automatically.
- **On the console**, the "Developer Command Prompt"/"Developer PowerShell" or `VsDevCmd.bat` sets it (to `<VS install dir>\VC\vcpkg`). It is **not** set in a normal command prompt.
- To use a separately installed vcpkg instance, set `VCPKG_ROOT` permanently to its folder (see `docs/Decisions.md` §4 for why the bundled instance is the default).

### After cloning

```bash
git clone https://github.com/aargenveldt/AVTail.git
```

No further manual step is needed:

- There are no checked-in build folders, solutions (`.sln`/`.vcxproj`) or dependencies – everything is created under `build/<preset>/` on the first configure.
- vcpkg installs the dependencies in manifest mode automatically during `cmake --preset …` or when the folder is opened in Visual Studio.
- The `builtin-baseline` in `vcpkg.json` pins the dependency versions. It comes from the vcpkg instance bundled with Visual Studio (field `embeddedsha` in `VC\vcpkg\vcpkg-bundle.json`, because that instance is not a Git repository – see `docs/Decisions.md` §4). Only read it again there when the baseline is to be updated deliberately.

Optional: personal additional presets belong into your own `CMakeUserPresets.json` – that file is excluded from Git.

### Building on the console

| Configure/build preset | Architecture | Configuration | Minimum Windows | Build folder |
|---|---|---|---|---|
| `default` | x64 | Debug | current baseline (`0x0A00`) | `build/default` |
| `release` | x64 | Release | current baseline | `build/release` |
| `x86-win7` | x86 | Debug | Windows 7 (`0x0601`) | `build/x86-win7` |
| `x86-win7-release` | x86 | Release | Windows 7 | `build/x86-win7-release` |

All presets use the **Ninja** generator and static libraries (vcpkg triplets `x64-windows-static` / `x86-windows-static`). All programs end up in `build/<preset>/bin/`: `AVTail.exe`, `AVTailSmokeTests.exe`, `TestDataGenerator.exe`.

The presets use `"strategy": "external"` for the architecture – **the compiler environment of the matching target architecture must be loaded first**, most easily with `VsDevCmd.bat` (or the "x64 Native Tools Command Prompt"):

```bat
rem x64 build (Debug); for Visual Studio 2022 replace "18" with "2022"
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
cd /d <path to AVTail>
cmake --preset default
cmake --build --preset default
ctest --test-dir build\default --output-on-failure
```

For the **Windows 7 target (x86)** load the x86 environment in a **new** console (a console cannot switch between the x64 and x86 environment):

```bat
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x86 -host_arch=x64
cd /d <path to AVTail>
cmake --preset x86-win7
cmake --build --preset x86-win7
ctest --test-dir build\x86-win7 --output-on-failure
```

Release builds likewise with `release` or `x86-win7-release`.

- `cmake --preset …` (configure) is only needed the first time and after changes to `CMakePresets.json`; `cmake --build` notices changes to `CMakeLists.txt` and sources itself.
- Build a single target: `cmake --build --preset default --target AVTail` (or `AVTailSmokeTests`, `TestDataGenerator`).
- Full rebuild: delete `build/<preset>` and configure again.

**Release builds check for local traces:** after linking, `cmake/CheckNoLocalTraces.cmake` fails the build if `AVTail.exe` contains the source or build folder, the user profile or `\Users\<user name>\`. Additional private terms can be set on the build machine only, in the environment variable `AVTAIL_PRIVATE_TRACES` (separated by `;`, case-insensitive) – never in the repository. The EXE contains only the file name of the PDB (`/PDBALTPATH:%_PDB%`), and release builds have no time stamps (`/Brepro`).

### Building in Visual Studio

AVTail is a pure CMake project – there is no `.sln`. Visual Studio opens it with its native CMake support (`docs/Decisions.md` §3):

1. **File → Open → Folder…** and choose the project folder (with `CMakeLists.txt`).
2. Visual Studio detects `CMakePresets.json` and configures automatically; vcpkg installs the dependencies (progress in the output window under "CMake"). The very first time this takes a few minutes.
3. Choose the **configure preset** in the toolbar: "x64 (Debug)", "x64 (Release)", "x86 (Windows 7 target, Debug)" or "x86 (Windows 7 target, Release)". Visual Studio loads the matching compiler environment itself.
4. **Build → Build All** (<kbd>Ctrl+Shift+B</kbd>).
5. Choose `AVTail.exe` as the **startup item**. In Solution Explorer, the view "CMake Targets" shows the targets like projects of a solution (AVTail, AVTailCommon, AVTailSmokeTests, TestDataGenerator).
6. **Start arguments (optional):** via **Debug → Debug and Launch Settings for AVTail** Visual Studio creates `.vs/launch.vs.json` (local, not versioned); add to the entry for `AVTail.exe`:

   ```json
   "args": [ "D:\\path\\to\\file.log" ]
   ```

7. Start with <kbd>F5</kbd> (debugger) or <kbd>Ctrl+F5</kbd>. Diagnostic output only goes to the diagnostic log (e.g. start argument `--log-level=Vbs`); `OutputDebugStringW` is not used.

The smoke tests can be run in Visual Studio via the **Test Explorer** (CTest integration) or by starting `AVTailSmokeTests.exe` as the startup item.

### Tests

`AVTailSmokeTests.exe` runs all smoke tests of the shared logic layer – file window (including offsets > 4 GiB), file monitoring, decoding, management layer, truncate/rewrite races, manual navigation, highlighting, filter engine and result list, filter groups and scoped groups, find, logging, command line, glob, macros, configuration (registry, TOML, export/import), help content and context-help coverage, and more. It reports `PASS`/`FAIL` per check and finally `ALL SMOKE TESTS PASSED` or `SMOKE TESTS FAILED` with the matching exit code:

```bat
build\default\bin\AVTailSmokeTests.exe
```

`ctest --test-dir build\<preset>` calls the same runner (one CTest entry) but only shows the overall result; use `--output-on-failure` or the runner directly for the individual messages. `AVTail.exe` does not run the smoke tests at start-up (`docs/Decisions.md` §24). The display controls themselves (`src/AVTail`) have no automated tests – they are checked in the running application (see the verification sections in `docs/Decisions.md`).

### Versioning

The version has the form **major.minor.patch** and is defined only in `project(AVTail VERSION …)` of the root `CMakeLists.txt`. From there it flows into the generated `AVTailVersion.h`, the VERSIONINFO resource and the About dialog, together with the Git state: the build number is the commit count, the product version shows the short commit hash and a trailing `+` for uncommitted changes (e.g. `1.0.0.2c3dcb+`).

| Part | Raised when |
|---|---|
| **Major** | set manually |
| **Minor** | a feature is added, or a revised feature changes its behavior |
| **Patch** | a bug fix, an optimization or any other code change that adds no feature and does not fundamentally change the behavior of an existing one |

Version 1.0.0 is the first complete version (V1). Every version change gets a short entry in the [version history](#version-history).

### Tools

- `TestDataGenerator.exe` creates test files (see `requirements/[09] Testdatengenerator.md` or `TestDataGenerator.exe --help`).
- `python tools/make_icon.py` regenerates the application icon `src/AVTail/resources/AVTail.ico` (plain Python, no extra packages).
- `python tools/make_toolbar_icons.py` creates `src/AVTail/resources/toolbar/*.ico` from the Fugue Icons in `third_party/fugue-icons/`.
- `THIRD-PARTY-NOTICES.txt` is generated by the build (`cmake/GenerateThirdPartyNotices.cmake`) from `third_party/licenses/` and `third_party/fugue-icons/LICENSE-ICONS.md`. The texts in `third_party/licenses/` come from the source archives of the versions in use (PCRE2 10.47, toml++) – update them together with the vcpkg baseline.
- `.github/workflows/release.yml` builds both release EXEs on GitHub when a tag `vX.Y.Z` is pushed, runs the smoke tests, attests the build provenance and creates a draft release. Its description starts with the entries of the [version history](#version-history) since the previous published release (`tools/Get-ReleaseNotes.ps1`); a missing entry for the tagged version stops the release. The description ends with the build information (MSVC toolset, PCRE2, toml++, vcpkg baseline; from `AVTailSmokeTests --build-info`, the same values as in the About dialog). `tools/Publish-GitHubRelease.ps1` then checks the draft, signs `SHA256SUMS.txt` locally and publishes it. Check a downloaded EXE with `gh attestation verify AVTail-x64.exe -R aargenveldt/AVTail`.
- `.github/workflows/deps-check.yml` runs monthly (and manually) and compares the library versions pinned by `builtin-baseline` in `vcpkg.json` with the current vcpkg catalog. If there are newer ones, it opens an issue with the label `dependencies` (or updates the open one). It changes nothing in the repository; update the baseline yourself with `vcpkg x-update-baseline`, or with the Claude Code skill `/update-deps` (`.claude/skills/update-deps/`): it checks for breaking changes, updates, builds, tests, tags and pushes.
- `tools/Sign-Release.ps1` (alternative for local builds) collects both release EXEs, `LICENSE` and `THIRD-PARTY-NOTICES.txt` into `dist\AVTail-<version>\`, writes and signs `SHA256SUMS.txt`; `tools/Verify-Release.ps1` checks a release folder (see [Download and requirements](#download-and-requirements)).

### Troubleshooting the build

| Symptom | Cause / remedy |
|---|---|
| `cmake --preset` reports `Could not find toolchain file: "/scripts/buildsystems/vcpkg.cmake"` | `VCPKG_ROOT` is not set – open the console via `VsDevCmd.bat`/Developer Command Prompt or set `VCPKG_ROOT` permanently. |
| `cmake` or `ninja` not found | Developer environment not loaded, or the component "C++ CMake tools for Windows" is missing. |
| `VsDevCmd.bat` reports that `vswhere.exe` is not recognized | Harmless if the environment works afterwards (`cmake --version` works, `VCPKG_ROOT` is set) – happens when the Visual Studio Installer folder is not in `PATH`. |
| Compiler/linker for the wrong architecture, link errors mixing `x86`/`x64` | Console opened with the wrong `-arch` – use `-arch=x86` for `x86-win7*`, `-arch=x64` for `default`/`release`. |
| vcpkg aborts with a missing/invalid baseline commit | No internet/Git connection on the first configure, or the `builtin-baseline` does not match the vcpkg instance – see `docs/Decisions.md` §4. |
| `LNK1168: cannot open bin\AVTail.exe for writing` | AVTail is still running (e.g. a test instance) – close it and build again. |
| Special characters appear as `â` or similar | Non-ASCII characters directly in the source: MSVC reads source files without BOM as Windows-1252. Write Unicode characters as numbers in code (e.g. `static_cast<wchar_t>(0x2191)`), see `docs/Decisions.md` §23. |
