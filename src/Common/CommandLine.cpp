#include "CommandLine.h"

#include <windows.h>

#include <cwctype>

#include "LogOptions.h"

namespace avtail {

namespace {

bool IsNameChar(wchar_t ch) {
    return (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z') || (ch >= L'0' && ch <= L'9') || ch == L'-';
}

std::wstring Lower(std::wstring text) {
    if (!text.empty()) {
        CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    }
    return text;
}

// Zerlegt ein Parameter-Argument. false = kein Parameter (eine Datei).
bool SplitParameter(const std::wstring& arg, std::wstring& name, std::optional<std::wstring>& value) {
    std::size_t start = 0;
    bool slashForm = false;
    if (arg.size() > 2 && arg[0] == L'-' && arg[1] == L'-') {
        start = 2;
    } else if (arg.size() > 1 && arg[0] == L'/') {
        start = 1;
        slashForm = true;
    } else {
        return false;
    }

    std::size_t end = start;
    if (arg[start] == L'?') {
        end = start + 1;
    } else {
        while (end < arg.size() && IsNameChar(arg[end])) {
            ++end;
        }
    }
    if (end == start) {
        return !slashForm;  // "--=x" ist ein (unbekannter) Parameter, "/\x" eine Datei.
    }
    if (end < arg.size()) {
        const wchar_t separator = arg[end];
        if (separator == L'=' || (slashForm && separator == L':')) {
            value = arg.substr(end + 1);
        } else if (slashForm) {
            return false;  // "/pfad/datei.log", "/datei.log".
        } else {
            // "--foo.log": unbekannter Parameter mit dem ganzen Text als Namen.
            name = Lower(arg.substr(start));
            return true;
        }
    }
    name = Lower(arg.substr(start, end - start));
    return true;
}

// [17] Datei-Argument mit optionalem Praefix der Zielansicht ("2:C:\x").
// Eine oder mehrere Ziffern vor dem ersten ":" sind ein Praefix; ein
// Laufwerksbuchstabe ("C:") nicht.
void AddFile(CommandLineOptions& options, const std::wstring& arg) {
    std::size_t digits = 0;
    while (digits < arg.size() && arg[digits] >= L'0' && arg[digits] <= L'9') {
        ++digits;
    }
    if (digits == 0 || digits >= arg.size() || arg[digits] != L':') {
        options.items.push_back({OpenItem::Kind::File, arg, 1});
        return;
    }
    const std::wstring prefix = arg.substr(0, digits);
    const std::wstring path = arg.substr(digits + 1);
    if ((prefix != L"1" && prefix != L"2") || path.empty()) {
        options.problems.push_back({CommandLineProblem::Kind::InvalidView, arg});
        return;
    }
    options.items.push_back({OpenItem::Kind::File, path, prefix == L"2" ? 2 : 1});
}

}  // namespace

CommandLineOptions ParseCommandLine(const std::vector<std::wstring>& args) {
    CommandLineOptions options;
    bool onlyFiles = false;

    for (const std::wstring& arg : args) {
        if (arg.empty()) {
            continue;
        }
        if (onlyFiles) {
            AddFile(options, arg);
            continue;
        }
        if (arg == L"--") {
            onlyFiles = true;
            continue;
        }

        std::wstring name;
        std::optional<std::wstring> value;
        if (!SplitParameter(arg, name, value)) {
            AddFile(options, arg);
            continue;
        }

        auto problem = [&](CommandLineProblem::Kind kind) { options.problems.push_back({kind, arg}); };
        // Ein Parameter ohne Wert; ein angehaengter Wert ist ein Fehler, der
        // Parameter gilt trotzdem.
        auto flag = [&]() {
            if (value) {
                problem(CommandLineProblem::Kind::UnexpectedValue);
            }
        };
        // Ein Parameter mit Pflichtwert; false = Wert fehlt.
        auto needsValue = [&]() {
            if (!value || value->empty()) {
                problem(CommandLineProblem::Kind::MissingValue);
                return false;
            }
            return true;
        };

        if (name == L"help" || name == L"?") {
            flag();
            options.help = true;
        } else if (name == L"help-panel") {
            flag();
            options.helpPanel = true;
        } else if (name == L"no-glob") {
            flag();
            options.noGlob = true;
        } else if (name == L"log") {
            flag();
            options.logRequested = true;
        } else if (name == L"no-log") {
            flag();
            options.noLog = true;
        } else if (name == L"log-overwrite") {
            flag();
            options.logRequested = true;
            options.logOverwrite = true;
        } else if (name == L"log-level") {
            options.logRequested = true;
            if (needsValue()) {
                options.logLevel = log::ParseLevel(*value);
                if (!options.logLevel) {
                    problem(CommandLineProblem::Kind::InvalidLevel);
                }
            }
        } else if (name == L"log-file") {
            options.logRequested = true;
            if (needsValue()) {
                options.logFile = *value;
            }
        } else if (name == L"log-generations") {
            options.logRequested = true;
            if (needsValue()) {
                options.logGenerations = log::ParseGenerations(*value);
                if (!options.logGenerations) {
                    problem(CommandLineProblem::Kind::InvalidGenerations);
                }
            }
        } else if (name == L"log-maxsize") {
            options.logRequested = true;
            if (needsValue()) {
                options.logMaxSize = log::ParseByteSize(*value);
                if (!options.logMaxSize) {
                    problem(CommandLineProblem::Kind::InvalidSize);
                }
            }
        } else if (name == L"export-config") {
            if (needsValue()) {
                options.exportConfig = *value;
            }
        } else if (name == L"import-config") {
            if (needsValue()) {
                options.importConfig = *value;
            }
        } else if (name == L"config-file") {
            if (needsValue()) {
                options.configFile = *value;
            }
        } else if (name == L"clear-configuration-from-registry") {
            flag();
            options.clearRegistry = true;
        } else if (name == L"fast-open") {
            if (needsValue()) {
                options.items.push_back({OpenItem::Kind::FastOpen, *value});
            }
        } else {
            options.unknown.push_back(arg);
        }
    }
    return options;
}

}  // namespace avtail
