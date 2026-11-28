#include "TomlFormat.h"

#include <cmath>
#include <cstdio>

// Nur der Parser wird gebraucht (geschrieben wird mit dem eigenen Writer):
// header-only ohne Formatierer spart deren Code und die Ryu-Tabellen von
// std::to_chars (src/Common/CMakeLists.txt).
#define TOML_HEADER_ONLY 1
#define TOML_ENABLE_FORMATTERS 0
#include <toml++/toml.hpp>

namespace avtail::cfg {

namespace {

// --- Writer ---

bool IsBareKey(const std::wstring& key) {
    if (key.empty()) {
        return false;
    }
    for (const wchar_t c : key) {
        const bool ok = (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') ||
                        c == L'_' || c == L'-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

std::wstring BasicString(const std::wstring& text) {
    std::wstring out = L"\"";
    for (const wchar_t c : text) {
        switch (c) {
            case L'"':
                out += L"\\\"";
                break;
            case L'\\':
                out += L"\\\\";
                break;
            case L'\b':
                out += L"\\b";
                break;
            case L'\t':
                out += L"\\t";
                break;
            case L'\n':
                out += L"\\n";
                break;
            case L'\f':
                out += L"\\f";
                break;
            case L'\r':
                out += L"\\r";
                break;
            default:
                if (c < 0x20 || c == 0x7F) {
                    wchar_t buffer[8]{};
                    swprintf_s(buffer, L"\\u%04X", static_cast<unsigned>(c));
                    out += buffer;
                } else {
                    out += c;
                }
                break;
        }
    }
    out += L"\"";
    return out;
}

std::wstring StringLiteral(const std::wstring& text) {
    bool wantsLiteral = false;
    bool literalPossible = true;
    for (const wchar_t c : text) {
        if (c == L'\\' || c == L'"') {
            wantsLiteral = true;
        }
        if (c == L'\'' || (c < 0x20 && c != L'\t') || c == 0x7F) {
            literalPossible = false;
        }
    }
    if (wantsLiteral && literalPossible) {
        return L"'" + text + L"'";
    }
    return BasicString(text);
}

std::wstring KeyText(const std::wstring& key) { return IsBareKey(key) ? key : BasicString(key); }

std::wstring InlineValue(const Node& node);

std::wstring InlineTable(const Node& node) {
    if (node.children.empty()) {
        return L"{}";
    }
    std::wstring out = L"{ ";
    bool first = true;
    for (const Node& child : node.children) {
        if (!first) {
            out += L", ";
        }
        first = false;
        out += KeyText(child.key) + L" = " + InlineValue(child);
    }
    out += L" }";
    return out;
}

std::wstring InlineValue(const Node& node) {
    switch (node.type) {
        case NodeType::String:
            return StringLiteral(node.text);
        case NodeType::Integer:
            return std::to_wstring(node.integer);
        case NodeType::Float:
        case NodeType::DateTime:
            return node.text;
        case NodeType::Boolean:
            return node.boolean ? L"true" : L"false";
        case NodeType::Table:
            return InlineTable(node);
        case NodeType::Array: {
            std::wstring out = L"[";
            bool first = true;
            for (const Node& child : node.children) {
                out += first ? L"" : L", ";
                first = false;
                out += InlineValue(child);
            }
            out += L"]";
            return out;
        }
    }
    return {};
}

class Writer {
public:
    std::wstring Run(const Node& root) {
        WriteComment(root.comment, 0);
        WriteBody(root, L"", 0);
        return out_;
    }

private:
    std::wstring out_;

    void Line(const std::wstring& text, int indent) {
        out_.append(static_cast<std::size_t>(indent), L' ');
        out_ += text;
        out_ += L'\n';
    }

    void BlankLine() {
        if (!out_.empty() && !(out_.size() >= 2 && out_[out_.size() - 1] == L'\n' && out_[out_.size() - 2] == L'\n')) {
            out_ += L'\n';
        }
    }

    void WriteComment(const std::wstring& comment, int indent) {
        if (comment.empty()) {
            return;
        }
        std::size_t start = 0;
        while (start <= comment.size()) {
            std::size_t end = comment.find(L'\n', start);
            if (end == std::wstring::npos) {
                end = comment.size();
            }
            std::wstring line = comment.substr(start, end - start);
            if (!line.empty() && line.back() == L'\r') {
                line.pop_back();
            }
            Line(line.empty() ? L"#" : L"# " + line, indent);
            start = end + 1;
        }
    }

    static bool IsSection(const Node& child) {
        if (child.compact) {
            return false;
        }
        return child.IsTable() || child.IsArrayOfTables();
    }

    void WriteBody(const Node& table, const std::wstring& path, int indent) {
        bool first = true;
        for (const Node& child : table.children) {
            if (IsSection(child)) {
                continue;
            }
            if (!child.comment.empty() && !first) {
                BlankLine();
            }
            first = false;
            WriteComment(child.comment, indent);
            if (child.IsArrayOfTables() && child.compact) {
                Line(KeyText(child.key) + L" = [", indent);
                for (const Node& item : child.children) {
                    WriteComment(item.comment, indent + 2);
                    Line(InlineTable(item) + L",", indent + 2);
                }
                Line(L"]", indent);
            } else {
                Line(KeyText(child.key) + L" = " + InlineValue(child), indent);
            }
        }
        for (const Node& child : table.children) {
            if (!IsSection(child) || !child.IsTable()) {
                continue;
            }
            const std::wstring childPath = path.empty() ? KeyText(child.key) : path + L"." + KeyText(child.key);
            const int childIndent = path.empty() ? 0 : indent + 2;
            BlankLine();
            WriteComment(child.comment, childIndent);
            Line(L"[" + childPath + L"]", childIndent);
            WriteBody(child, childPath, childIndent);
        }
        for (const Node& child : table.children) {
            if (!IsSection(child) || !child.IsArray()) {
                continue;
            }
            const std::wstring childPath = path.empty() ? KeyText(child.key) : path + L"." + KeyText(child.key);
            const int childIndent = path.empty() ? 0 : indent + 2;
            bool firstItem = true;
            for (const Node& item : child.children) {
                BlankLine();
                if (firstItem) {
                    WriteComment(child.comment, childIndent);
                    firstItem = false;
                }
                WriteComment(item.comment, childIndent);
                Line(L"[[" + childPath + L"]]", childIndent);
                WriteBody(item, childPath, childIndent);
            }
        }
    }
};

// --- Reader ---

Position PositionOf(const toml::source_region& region) {
    return Position{static_cast<int>(region.begin.line), static_cast<int>(region.begin.column)};
}

std::wstring Wide(std::string_view text) { return Utf8ToWide(text); }

// Gleitkomma- und Datum/Zeit-Werte nur als Text (die Konfiguration hat
// keine Gleitkommawerte; das Datum zeigt der Importdialog) - in
// TOML-Schreibweise, ohne die Formatierer von toml++.
std::wstring FloatText(double value) {
    if (std::isnan(value)) {
        return L"nan";
    }
    if (std::isinf(value)) {
        return value < 0 ? L"-inf" : L"inf";
    }
    wchar_t buffer[40]{};
    std::swprintf(buffer, std::size(buffer), L"%.17g", value);
    return buffer;
}

std::wstring DateText(const toml::date& date) {
    wchar_t buffer[16]{};
    std::swprintf(buffer, std::size(buffer), L"%04u-%02u-%02u", static_cast<unsigned>(date.year),
                  static_cast<unsigned>(date.month), static_cast<unsigned>(date.day));
    return buffer;
}

std::wstring TimeText(const toml::time& time) {
    wchar_t buffer[32]{};
    std::swprintf(buffer, std::size(buffer), L"%02u:%02u:%02u", static_cast<unsigned>(time.hour),
                  static_cast<unsigned>(time.minute), static_cast<unsigned>(time.second));
    std::wstring text = buffer;
    if (time.nanosecond != 0) {
        std::swprintf(buffer, std::size(buffer), L".%09u", static_cast<unsigned>(time.nanosecond));
        std::wstring fraction = buffer;
        while (fraction.back() == L'0') {
            fraction.pop_back();
        }
        text += fraction;
    }
    return text;
}

std::wstring DateTimeText(const toml::date_time& value) {
    std::wstring text = DateText(value.date) + L"T" + TimeText(value.time);
    if (value.offset) {
        const int minutes = value.offset->minutes;
        if (minutes == 0) {
            text += L"Z";
        } else {
            const int magnitude = minutes < 0 ? -minutes : minutes;
            wchar_t buffer[16]{};
            std::swprintf(buffer, std::size(buffer), L"%c%02d:%02d", minutes < 0 ? L'-' : L'+', magnitude / 60,
                          magnitude % 60);
            text += buffer;
        }
    }
    return text;
}

Node Convert(const toml::node& value) {
    Node node;
    node.position = PositionOf(value.source());
    if (const toml::table* table = value.as_table()) {
        node.type = NodeType::Table;
        for (const auto& [name, child] : *table) {
            Node converted = Convert(child);
            converted.key = Wide(name.str());
            node.children.push_back(std::move(converted));
        }
    } else if (const toml::array* array = value.as_array()) {
        node.type = NodeType::Array;
        for (const toml::node& child : *array) {
            node.children.push_back(Convert(child));
        }
    } else if (const auto* text = value.as_string()) {
        node.type = NodeType::String;
        node.text = Wide(text->get());
    } else if (const auto* integer = value.as_integer()) {
        node.type = NodeType::Integer;
        node.integer = integer->get();
    } else if (const auto* flag = value.as_boolean()) {
        node.type = NodeType::Boolean;
        node.boolean = flag->get();
    } else if (const auto* number = value.as_floating_point()) {
        node.type = NodeType::Float;
        node.text = FloatText(number->get());
    } else {
        node.type = NodeType::DateTime;
        if (const auto* dateTime = value.as_date_time()) {
            node.text = DateTimeText(dateTime->get());
        } else if (const auto* date = value.as_date()) {
            node.text = DateText(date->get());
        } else if (const auto* time = value.as_time()) {
            node.text = TimeText(time->get());
        }
    }
    return node;
}

}  // namespace

std::string WriteToml(const Node& root) { return WideToUtf8(Writer().Run(root)); }

std::wstring TomlLibraryVersion() {
    return std::to_wstring(TOML_LIB_MAJOR) + L"." + std::to_wstring(TOML_LIB_MINOR) + L"." +
           std::to_wstring(TOML_LIB_PATCH);
}

bool ReadToml(std::string_view utf8, Node& root, ReadError& error) {
    try {
        toml::table table = toml::parse(utf8);
        root = Convert(table);
        root.key.clear();
        return true;
    } catch (const toml::parse_error& failure) {
        error.message = Wide(failure.description());
        error.position = PositionOf(failure.source());
        return false;
    }
}

}  // namespace avtail::cfg
