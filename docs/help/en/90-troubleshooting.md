# Troubleshooting {#troubleshooting}

| Problem | What to check |
|---|---|
| Special characters look wrong | the encoding of the tab (toolbar box Encoding); try UTF-8, UTF-16 or a code page - see [Encoding](#files.encoding) |
| The view does not move with new lines | Follow Tail is paused (amber mark): <kbd>Ctrl+End</kbd> or a click on the notice bar - see [Follow Tail](#views.follow-tail) |
| The filter finds nothing | Regex or Textsearch, Ignore Case, Whole word and Invert match next to the input; for a group, open it with <kbd>Ctrl+E</kbd> |
| The filter shows hits late | a [scoped group](#filter.scoped-groups) holds hits back until its group is decided |
| The input blinks | the regular expression is invalid; the header shows the error |
| Highlighting is missing | the tab uses another configuration set (toolbar box); the rule is below a whole-line rule without "Always" - see [priority](#highlighting.rules) |
| A wildcard pattern opens nothing | hidden files and folders are only matched by patterns starting with a dot; check the pattern in the Fast Open dialog with Preview |
| Settings are not saved | AVTail may use a read-only configuration file - see [storage](#options.storage) |

## Diagnostic logging {#troubleshooting.logging}

For problems that are hard to reproduce, AVTail can write a diagnostic log.

- Switch it on on the page [Diagnostic Logging](#options.logging) or for a
  single run with `--log` (and `--log-level=Dbg` for more detail).
- Default file: `%LOCALAPPDATA%\Aargenveldt\AVTail\AVTail.log`; older files
  are kept as generations.
- Levels: Err, Wrn, Inf (default), Dbg, Trc, Vbs - each includes the
  previous ones.
- **Help › Write Diagnostic State to Log** writes the current state (windows,
  tabs, configuration sets, settings, memory) regardless of the level.
- Several instances write into the same file; every line names its process.
- After a crash AVTail can write a crash dump (option "Write a crash dump").

# Dialogs {#dialogs}

Overview of the dialogs and where they are described:

| Dialog | Opened with | Topic |
|---|---|---|
| Open | File › Open..., <kbd>Ctrl+O</kbd> | [Open a file](#files.open) |
| Fast Open Groups | File › Fast Open Groups... | [Fast Open Groups dialog](#files.fast-open.dialog) |
| Save Filter Results, Start Spooling | <kbd>Ctrl+S</kbd>, <kbd>Ctrl+Shift+S</kbd> | [Save and spool](#filter.export) |
| Goto Line | <kbd>Ctrl+G</kbd> | [Goto Line](#views.goto) |
| Find | <kbd>Ctrl+F</kbd> | [Find](#views.find) |
| Code Page, Font, Font Options | View › Encoding, View › Font | [Encoding](#files.encoding), [Display](#views.display) |
| Highlighting | <kbd>Ctrl+H</kbd> | [Highlighting dialog](#highlighting.dialog) |
| Favorites | <kbd>Ctrl+Shift+D</kbd> | [Favorites dialog](#favorites.dialog) |
| Group editing | <kbd>Ctrl+E</kbd> | [Group editing dialog](#filter.groups.dialog) |
| Configuration Sets, Add References | <kbd>Ctrl+Shift+K</kbd> | [Configuration sets dialog](#config-sets.dialog), [References](#config-sets.references) |
| Options | Tools › Options... | [Options](#options) |
| Export / Import Configuration | Tools menu | [Export and import](#options.transfer) |
| Help, Cheat sheets | <kbd>F1</kbd>, Help menu | [Help window](#help.window) |
| About, Licenses | Help menu | [About](#about) |

In every dialog, <kbd>F1</kbd> shows its topic.

# About AVTail {#about}

**Help › About** shows the version of AVTail (with the build number and the
architecture of the build, x64 or x86), a link
to the project page on GitHub and the versions of the components it
contains. The section **Build information** names the versions AVTail was
built with - MSVC toolset (compiler and static C/C++ runtime), PCRE2,
toml++ - and the vcpkg baseline (the commit that fixes the library
versions); the text can be selected and copied. **Help › Licenses...** (also the
button Licenses... in the About dialog) shows the license of AVTail and the
license texts of the included components.

AVTail is free software under the MIT License: it may be used, copied,
changed and passed on, also in modified versions, as long as the copyright
notice and the license text are kept
(`Copyright (c) 2026-2027 aargenveldt (https://github.com/aargenveldt/AVTail)`).

Included components:

- PCRE2 - the engine for regular expressions,
- toml++ - reading of configuration files,
- Fugue Icons - toolbar symbols.

AVTail is a single program file without installation. It runs on Windows 7
SP1 and later.
