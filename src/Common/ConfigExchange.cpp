#include "ConfigExchange.h"

#include <algorithm>
#include <cwctype>
#include <map>
#include <set>
#include <utility>

#include "ConfigSetReferences.h"
#include "EncodingChoice.h"
#include "FilterProgram.h"
#include "FilterResultStore.h"
#include "HighlightRuleList.h"
#include "Matcher.h"

namespace avtail::exchange {

namespace {

using cfg::Node;
using cfg::NodeType;

constexpr wchar_t kFileKey[] = L"file";
constexpr wchar_t kOptionsKey[] = L"options";
constexpr wchar_t kConfigSetKey[] = L"configSet";
constexpr wchar_t kFastOpenKey[] = L"fastOpenGroup";

// --- Texte fuer Aufzaehlungen ---

struct DecorationName {
    Decoration flag;
    const wchar_t* name;
};
constexpr DecorationName kDecorations[] = {
    {Decoration::Bold, L"bold"},
    {Decoration::Italic, L"italic"},
    {Decoration::Underline, L"underline"},
    {Decoration::Strikethrough, L"strikethrough"},
    {Decoration::DoubleStrikethrough, L"doubleStrikethrough"},
    {Decoration::LetterSpaced, L"letterSpaced"},
};

std::wstring Lower(std::wstring text) {
    for (wchar_t& c : text) {
        c = static_cast<wchar_t>(std::towlower(c));
    }
    return text;
}

std::wstring Trim(const std::wstring& text) {
    const std::size_t first = text.find_first_not_of(L" \t");
    if (first == std::wstring::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(L" \t");
    return text.substr(first, last - first + 1);
}

const wchar_t* SearchModeText(SearchMode mode) { return mode == SearchMode::PlainText ? L"text" : L"regex"; }

const wchar_t* AreaComment(Area area) {
    switch (area) {
        case Area::Options:
            return L"Configuration options (Tools > Options). Options missing here keep their value on import.";
        case Area::ConfigSets:
            return L"Configuration sets with their highlighting rules ([[configSet.rule]]) and search favorites\n"
                   L"([[configSet.favorite]]). Entries with refSet are references to the entry with the same id\n"
                   L"in the configuration set refSet.\n"
                   L"Values: patternMode \"glob\" | \"regex\"; mode \"regex\" | \"text\"; scope \"matches\" | "
                   L"\"wholeLine\";\n"
                   L"colors \"#RRGGBB\"; fontSize in points or \"+10%\" ... \"+30%\", \"-10%\" ... \"-30%\" (rules);\n"
                   L"decoration: \"bold\", \"italic\", \"underline\", \"strikethrough\", \"doubleStrikethrough\", "
                   L"\"letterSpaced\";\n"
                   L"controlChars \"off\" | \"replacement\" | \"abbreviation\".";
        case Area::FastOpen:
            return L"Fast Open groups. Entries: kind \"glob\" | \"regex\"; folder and recursive only for \"regex\";\n"
                   L"view 2 opens the entry in the second view (default: the first).";
    }
    return L"";
}

// --- Export ---

Node ColorNode(COLORREF color) { return Node::String(ColorText(color)); }

Node DecorationNode(Decoration decoration) {
    Node list = Node::Array();
    for (const DecorationName& item : kDecorations) {
        if ((decoration & item.flag) != Decoration::None) {
            list.Append(Node::String(item.name));
        }
    }
    return list;
}

void ExportOptions(Node& root, const SettingsValues& values, const std::vector<OptionSpec>& specs, bool comments) {
    Node& options = root.Add(kOptionsKey, Node::Table());
    if (comments) {
        options.comment = AreaComment(Area::Options);
    }
    // Die Untertabellen in der Reihenfolge ihres ersten Auftretens.
    std::vector<std::wstring> subkeys;
    for (const OptionSpec& spec : specs) {
        if (!spec.subkey.empty() && std::find(subkeys.begin(), subkeys.end(), spec.subkey) == subkeys.end()) {
            subkeys.push_back(spec.subkey);
        }
    }
    for (const std::wstring& subkey : subkeys) {
        options.Add(subkey, Node::Table());
    }
    for (const OptionSpec& spec : specs) {
        const auto it = values.find(spec.key);
        const std::wstring text = it != values.end() ? it->second : spec.defaultValue;
        Node value;
        switch (spec.type) {
            case OptionSpec::Type::Bool:
                value = Node::Boolean(text == L"1");
                break;
            case OptionSpec::Type::Int: {
                const std::optional<std::int64_t> number = ParseIntInRange(text, spec.minValue, spec.maxValue);
                value = Node::Integer(number.value_or(ParseIntInRange(spec.defaultValue, spec.minValue,
                                                                      spec.maxValue).value_or(spec.minValue)));
                break;
            }
            case OptionSpec::Type::Text:
                value = Node::String(text);
                break;
        }
        if (comments) {
            value.comment = spec.comment;
        }
        Node& table = spec.subkey.empty() ? options : *options.Find(spec.subkey);
        // Die Untertabellen stehen im Writer ohnehin hinter den Werten.
        table.Add(spec.key, std::move(value));
    }
}

Node ExportRule(const HighlightRuleEntry& entry) {
    Node node = Node::Table();
    node.Add(L"id", Node::String(entry.id));
    if (entry.IsReference()) {
        node.Add(L"refSet", Node::String(entry.refSet));
        return node;
    }
    const HighlightRule& rule = entry.rule;
    node.Add(L"text", Node::String(rule.pattern));
    node.Add(L"mode", Node::String(SearchModeText(rule.mode)));
    node.Add(L"ignoreCase", Node::Boolean(rule.caseInsensitive));
    node.Add(L"wholeWord", Node::Boolean(rule.wholeWord));
    node.Add(L"invert", Node::Boolean(rule.invert));
    node.Add(L"scope", Node::String(rule.scope == RuleScope::Matches ? L"matches" : L"wholeLine"));
    node.Add(L"highlightAlways", Node::Boolean(rule.highlightAlways));
    if (rule.style.foreground) {
        node.Add(L"foreground", ColorNode(*rule.style.foreground));
    }
    if (rule.style.background) {
        node.Add(L"background", ColorNode(*rule.style.background));
    }
    if (entry.customForeground) {
        node.Add(L"customForeground", ColorNode(*entry.customForeground));
    }
    if (entry.customBackground) {
        node.Add(L"customBackground", ColorNode(*entry.customBackground));
    }
    if (rule.style.fontFamily) {
        node.Add(L"fontFace", Node::String(*rule.style.fontFamily));
    }
    if (rule.style.fontSize) {
        node.Add(L"fontSize", Node::String(FontSizeText(*rule.style.fontSize)));
    }
    if (rule.style.decoration) {
        node.Add(L"decoration", DecorationNode(*rule.style.decoration));
    }
    return node;
}

Node ExportFavorite(const FilterGroup& group) {
    Node node = Node::Table();
    node.Add(L"id", Node::String(group.id));
    if (group.IsReference()) {
        node.Add(L"refSet", Node::String(group.refSet));
        return node;
    }
    node.Add(L"name", Node::String(group.name));
    node.Add(L"description", Node::String(group.description));
    if (group.IsScoped()) {
        // [20] Scoped group - ohne "kind" ist es eine List of expressions.
        node.Add(L"kind", Node::String(L"scoped"));
        node.Add(L"terminator", Node::Boolean(group.hasTerminator));
        node.Add(L"maxLines", Node::Integer(group.maxLines));
        node.Add(L"singleOpen", Node::Boolean(group.singleOpen));
    }
    Node& entries = node.Add(L"entries", Node::Array());
    entries.compact = true;
    for (const FilterEntry& entry : group.entries) {
        Node& item = entries.Append(Node::Table());
        item.Add(L"text", Node::String(entry.text));
        item.Add(L"mode", Node::String(SearchModeText(entry.mode)));
        item.Add(L"ignoreCase", Node::Boolean(entry.caseInsensitive));
        item.Add(L"wholeWord", Node::Boolean(entry.wholeWord));
        item.Add(L"invert", Node::Boolean(entry.invert));
        if (!entry.description.empty()) {
            item.Add(L"description", Node::String(entry.description));
        }
    }
    return node;
}

Node ExportConfigSet(const ConfigSet& set) {
    Node node = Node::Table();
    node.Add(L"id", Node::String(set.id));
    if (!set.IsDefault()) {
        node.Add(L"name", Node::String(set.name));
    }
    node.Add(L"description", Node::String(set.description));
    if (!set.IsDefault()) {
        node.Add(L"visible", Node::Boolean(set.visible));
        node.Add(L"patternEnabled", Node::Boolean(set.patternEnabled));
        node.Add(L"patternMode", Node::String(set.patternMode == PatternMode::Regex ? L"regex" : L"glob"));
        node.Add(L"pattern", Node::String(set.pattern));
        const DisplayDefaults& display = set.display;
        if (display.fontFace) {
            node.Add(L"fontFace", Node::String(*display.fontFace));
        }
        if (display.fontPointSize) {
            node.Add(L"fontSize", Node::Integer(*display.fontPointSize));
        }
        if (display.decoration) {
            node.Add(L"decoration", DecorationNode(*display.decoration));
        }
        if (display.foreground) {
            node.Add(L"foreground", ColorNode(*display.foreground));
        }
        if (display.background) {
            node.Add(L"background", ColorNode(*display.background));
        }
        if (display.encoding) {
            node.Add(L"encoding", Node::String(EncodingChoiceLabel(*display.encoding)));
        }
        // [24] Phase 2
        if (display.controlChars) {
            const wchar_t* names[] = {L"off", L"replacement", L"abbreviation"};
            node.Add(L"controlChars", Node::String(names[static_cast<int>(*display.controlChars)]));
        }
        if (display.controlCharReplacement) {
            node.Add(L"controlCharReplacement", Node::String(*display.controlCharReplacement));
        }
        if (display.showUnicodeFormatChars) {
            node.Add(L"showUnicodeFormatChars", Node::Boolean(*display.showUnicodeFormatChars));
        }
        if (display.showTabArrows) {
            node.Add(L"showTabArrows", Node::Boolean(*display.showTabArrows));
        }
        if (display.showLineEnds) {
            node.Add(L"showLineEnds", Node::Boolean(*display.showLineEnds));
        }
    }
    if (!set.rules.empty()) {
        Node& rules = node.Add(L"rule", Node::Array());
        for (const HighlightRuleEntry& entry : set.rules) {
            rules.Append(ExportRule(entry));
        }
    }
    if (!set.favorites.empty()) {
        Node& favorites = node.Add(L"favorite", Node::Array());
        for (const FilterGroup& group : set.favorites) {
            favorites.Append(ExportFavorite(group));
        }
    }
    return node;
}

Node ExportFastOpenGroup(const FastOpenGroup& group) {
    Node node = Node::Table();
    node.Add(L"id", Node::String(group.id));
    node.Add(L"name", Node::String(group.name));
    node.Add(L"description", Node::String(group.description));
    node.Add(L"enabled", Node::Boolean(group.enabled));
    node.Add(L"baseFolder", Node::String(group.baseFolder));
    Node& entries = node.Add(L"entries", Node::Array());
    entries.compact = true;
    for (const FastOpenEntry& entry : group.entries) {
        Node& item = entries.Append(Node::Table());
        const bool regex = entry.kind == FastOpenEntry::Kind::Regex;
        item.Add(L"kind", Node::String(regex ? L"regex" : L"glob"));
        item.Add(L"pattern", Node::String(entry.pattern));
        if (regex) {
            item.Add(L"folder", Node::String(entry.folder));
            item.Add(L"recursive", Node::Boolean(entry.recursive));
        }
        // [17] Zielansicht - nur die zweite (Standard: die erste).
        if (entry.view == 2) {
            item.Add(L"view", Node::Integer(2));
        }
    }
    return node;
}

// --- Import ---

class Context {
public:
    explicit Context(std::vector<std::wstring>& warnings) : warnings_(warnings) {}

    void Warn(const Node& at, const std::wstring& path, const std::wstring& text) {
        std::wstring line;
        if (at.position.line > 0) {
            line = L"line " + std::to_wstring(at.position.line) + L": ";
        }
        warnings_.push_back(line + path + L": " + text);
    }

private:
    std::vector<std::wstring>& warnings_;
};

std::wstring Join(const std::wstring& path, const std::wstring& key) { return path.empty() ? key : path + L"." + key; }

// Liest die Felder einer Tabelle typgeprueft; unbekannte Schluessel melden
// Finish(). Ein Wert mit falschem Typ wird uebergangen (Warnung).
class Fields {
public:
    Fields(const Node& table, std::wstring path, Context& context)
        : table_(table), path_(std::move(path)), context_(context) {}

    const std::wstring& Path() const { return path_; }

    const Node* Raw(const wchar_t* key) {
        used_.insert(key);
        return table_.Find(key);
    }

    std::optional<std::wstring> String(const wchar_t* key) {
        const Node* node = Typed(key, NodeType::String);
        return node ? std::optional<std::wstring>(node->text) : std::nullopt;
    }

    std::optional<bool> Bool(const wchar_t* key) {
        const Node* node = Typed(key, NodeType::Boolean);
        return node ? std::optional<bool>(node->boolean) : std::nullopt;
    }

    std::optional<std::int64_t> Int(const wchar_t* key) {
        const Node* node = Typed(key, NodeType::Integer);
        return node ? std::optional<std::int64_t>(node->integer) : std::nullopt;
    }

    const Node* List(const wchar_t* key) { return Typed(key, NodeType::Array); }

    // Einer von `names` (ohne Gross-/Kleinschreibung); Index bzw. nullopt.
    std::optional<std::size_t> Choice(const wchar_t* key, std::initializer_list<const wchar_t*> names) {
        const std::optional<std::wstring> text = String(key);
        if (!text) {
            return std::nullopt;
        }
        std::size_t index = 0;
        for (const wchar_t* name : names) {
            if (Lower(*text) == Lower(name)) {
                return index;
            }
            ++index;
        }
        std::wstring allowed;
        for (const wchar_t* name : names) {
            allowed += (allowed.empty() ? L"\"" : L", \"") + std::wstring(name) + L"\"";
        }
        Warn(key, L"invalid value \"" + *text + L"\" (allowed: " + allowed + L") - ignored");
        return std::nullopt;
    }

    std::optional<COLORREF> Color(const wchar_t* key) {
        const std::optional<std::wstring> text = String(key);
        if (!text) {
            return std::nullopt;
        }
        const std::optional<std::uint32_t> color = ParseColorText(*text);
        if (!color) {
            Warn(key, L"invalid color \"" + *text + L"\" (expected \"#RRGGBB\") - ignored");
            return std::nullopt;
        }
        return static_cast<COLORREF>(*color);
    }

    std::optional<Decoration> Decorations(const wchar_t* key) {
        const Node* list = List(key);
        if (!list) {
            return std::nullopt;
        }
        unsigned flags = 0;
        for (const Node& item : list->children) {
            bool known = false;
            if (item.type == NodeType::String) {
                for (const DecorationName& name : kDecorations) {
                    if (Lower(item.text) == Lower(name.name)) {
                        flags |= static_cast<unsigned>(name.flag);
                        known = true;
                    }
                }
            }
            if (!known) {
                context_.Warn(item, Join(path_, key),
                              L"unknown decoration \"" + (item.type == NodeType::String ? item.text : item.TypeName()) +
                                  L"\" - ignored");
            }
        }
        return static_cast<Decoration>(flags);
    }

    void Warn(const wchar_t* key, const std::wstring& text) {
        const Node* node = table_.Find(key);
        context_.Warn(node ? *node : table_, Join(path_, key), text);
    }

    // Meldet die nicht gelesenen Schluessel.
    void Finish() {
        for (const Node& child : table_.children) {
            if (used_.count(child.key) == 0) {
                context_.Warn(child, Join(path_, child.key), L"unknown key - ignored");
            }
        }
    }

private:
    const Node& table_;
    std::wstring path_;
    Context& context_;
    std::set<std::wstring> used_;

    const Node* Typed(const wchar_t* key, NodeType type) {
        const Node* node = Raw(key);
        if (!node) {
            return nullptr;
        }
        if (node->type != type) {
            Node expected;
            expected.type = type;
            context_.Warn(*node, Join(path_, key),
                          std::wstring(L"expected ") + expected.TypeName() + L", found " + node->TypeName() +
                              L" - ignored");
            return nullptr;
        }
        return node;
    }
};

void ImportOptionTable(const Node& table, const std::wstring& subkey, const std::vector<OptionSpec>& specs,
                       Context& context, SettingsValues& values) {
    // Fruehere Schluessel zuerst, als stuenden dort die heutigen - ein
    // zugleich vorhandener eigener Wert ueberschreibt sie danach.
    Node renamed = Node::Table();
    for (const Node& child : table.children) {
        for (const OptionSpec& spec : specs) {
            if (spec.subkey == subkey && !spec.legacyKey.empty() && spec.legacyKey == child.key) {
                Node copy = child;
                copy.key = spec.key;
                renamed.children.push_back(std::move(copy));
            }
        }
    }
    if (!renamed.children.empty()) {
        ImportOptionTable(renamed, subkey, specs, context, values);
    }
    const std::wstring path = subkey.empty() ? std::wstring(kOptionsKey) : Join(kOptionsKey, subkey);
    for (const Node& child : table.children) {
        const std::wstring keyPath = Join(path, child.key);
        const OptionSpec* spec = nullptr;
        for (const OptionSpec& candidate : specs) {
            if (candidate.key == child.key && candidate.subkey == subkey) {
                spec = &candidate;
                break;
            }
        }
        if (!spec) {
            if (subkey.empty() && child.IsTable()) {
                const bool known = std::any_of(specs.begin(), specs.end(),
                                               [&child](const OptionSpec& s) { return s.subkey == child.key; });
                if (known) {
                    ImportOptionTable(child, child.key, specs, context, values);
                    continue;
                }
            }
            // Fruehere Schluessel: siehe unten.
            const bool legacy = std::any_of(specs.begin(), specs.end(), [&](const OptionSpec& s) {
                return s.subkey == subkey && !s.legacyKey.empty() && s.legacyKey == child.key;
            });
            if (!legacy) {
                context.Warn(child, keyPath, L"unknown option - ignored");
            }
            continue;
        }
        switch (spec->type) {
            case OptionSpec::Type::Bool:
                if (child.type != NodeType::Boolean) {
                    context.Warn(child, keyPath, std::wstring(L"expected boolean, found ") + child.TypeName() +
                                                     L" - option keeps its value");
                    break;
                }
                values[spec->key] = child.boolean ? L"1" : L"0";
                break;
            case OptionSpec::Type::Int: {
                if (child.type != NodeType::Integer) {
                    context.Warn(child, keyPath, std::wstring(L"expected integer, found ") + child.TypeName() +
                                                     L" - option keeps its value");
                    break;
                }
                std::int64_t value = child.integer;
                if (value < spec->minValue || value > spec->maxValue) {
                    const std::int64_t clamped = std::clamp<std::int64_t>(value, spec->minValue, spec->maxValue);
                    context.Warn(child, keyPath,
                                 L"value " + std::to_wstring(value) + L" outside " + std::to_wstring(spec->minValue) +
                                     L" - " + std::to_wstring(spec->maxValue) + L", set to " +
                                     std::to_wstring(clamped));
                    value = clamped;
                }
                values[spec->key] = std::to_wstring(value);
                break;
            }
            case OptionSpec::Type::Text: {
                if (child.type != NodeType::String) {
                    context.Warn(child, keyPath, std::wstring(L"expected string, found ") + child.TypeName() +
                                                     L" - option keeps its value");
                    break;
                }
                if (spec->validate) {
                    if (const std::optional<std::wstring> problem = spec->validate(child.text)) {
                        context.Warn(child, keyPath,
                                     L"invalid value \"" + child.text + L"\" (" + *problem +
                                         L") - option keeps its value");
                        break;
                    }
                }
                values[spec->key] = spec->normalize ? spec->normalize(child.text) : child.text;
                break;
            }
        }
    }
}

std::optional<HighlightRuleEntry> ImportRule(const Node& node, const std::wstring& path, Context& context) {
    if (!node.IsTable()) {
        context.Warn(node, path, std::wstring(L"expected table, found ") + node.TypeName() + L" - ignored");
        return std::nullopt;
    }
    Fields fields(node, path, context);
    HighlightRuleEntry entry;
    entry.id = fields.String(L"id").value_or(L"");
    entry.refSet = fields.String(L"refSet").value_or(L"");
    if (entry.IsReference()) {
        fields.Finish();
        if (entry.id.empty()) {
            context.Warn(node, path, L"reference without id - ignored");
            return std::nullopt;
        }
        return entry;
    }
    HighlightRule& rule = entry.rule;
    rule.pattern = fields.String(L"text").value_or(L"");
    rule.mode = SearchMode::Regex;  // fehlt "mode": wie beim Lesen aus der Registry.
    if (const auto mode = fields.Choice(L"mode", {L"regex", L"text"})) {
        rule.mode = *mode == 0 ? SearchMode::Regex : SearchMode::PlainText;
    }
    rule.caseInsensitive = fields.Bool(L"ignoreCase").value_or(false);
    rule.wholeWord = fields.Bool(L"wholeWord").value_or(false);
    rule.invert = fields.Bool(L"invert").value_or(false);
    rule.highlightAlways = fields.Bool(L"highlightAlways").value_or(false);
    if (const auto scope = fields.Choice(L"scope", {L"matches", L"wholeLine"})) {
        rule.scope = *scope == 0 ? RuleScope::Matches : RuleScope::WholeLine;
    }
    rule.style.foreground = fields.Color(L"foreground");
    rule.style.background = fields.Color(L"background");
    entry.customForeground = fields.Color(L"customForeground");
    entry.customBackground = fields.Color(L"customBackground");
    if (const auto face = fields.String(L"fontFace")) {
        rule.style.fontFamily = *face;
    }
    if (const Node* size = fields.Raw(L"fontSize")) {
        std::optional<FontSizeSpec> spec;
        if (size->type == NodeType::String) {
            spec = ParseFontSizeText(size->text);
        } else if (size->type == NodeType::Integer) {
            spec = ParseFontSizeText(std::to_wstring(size->integer));
        }
        if (spec) {
            rule.style.fontSize = spec;
        } else {
            context.Warn(*size, Join(path, L"fontSize"), L"invalid font size - ignored");
        }
    }
    if (const auto decoration = fields.Decorations(L"decoration")) {
        rule.style.decoration = decoration;
    }
    fields.Finish();
    if (rule.pattern.empty()) {
        context.Warn(node, path, L"rule without text - ignored");
        return std::nullopt;
    }
    // Wie der Highlighting-Dialog: ein ungueltiger Ausdruck wird nicht
    // uebernommen.
    if (rule.mode == SearchMode::Regex) {
        if (const std::optional<std::wstring> problem = ValidateRegex(rule.pattern, rule.caseInsensitive)) {
            context.Warn(node, path, L"invalid regular expression (" + *problem + L") - rule ignored");
            return std::nullopt;
        }
    }
    return entry;
}

std::optional<FilterGroup> ImportFavorite(const Node& node, const std::wstring& path, Context& context) {
    if (!node.IsTable()) {
        context.Warn(node, path, std::wstring(L"expected table, found ") + node.TypeName() + L" - ignored");
        return std::nullopt;
    }
    Fields fields(node, path, context);
    FilterGroup group;
    group.id = fields.String(L"id").value_or(L"");
    group.refSet = fields.String(L"refSet").value_or(L"");
    if (group.IsReference()) {
        fields.Finish();
        if (group.id.empty()) {
            context.Warn(node, path, L"reference without id - ignored");
            return std::nullopt;
        }
        return group;
    }
    group.name = fields.String(L"name").value_or(L"");
    group.description = fields.String(L"description").value_or(L"");
    if (const auto kind = fields.Choice(L"kind", {L"list", L"scoped"})) {
        group.kind = *kind == 1 ? FilterGroupKind::Scoped : FilterGroupKind::List;
    }
    const std::optional<bool> terminator = fields.Bool(L"terminator");
    const std::optional<std::int64_t> maxLines = fields.Int(L"maxLines");
    const std::optional<bool> singleOpen = fields.Bool(L"singleOpen");
    if (group.IsScoped()) {
        group.hasTerminator = terminator.value_or(false);
        if (maxLines && (*maxLines < 0 || *maxLines > kMaxScopedMaxLines)) {
            context.Warn(node, path, L"maxLines " + std::to_wstring(*maxLines) + L" out of range (0.." +
                                         std::to_wstring(kMaxScopedMaxLines) + L") - default used");
        } else {
            group.maxLines = static_cast<std::uint32_t>(maxLines.value_or(0));
        }
        group.singleOpen = singleOpen.value_or(false);
    }
    if (const Node* entries = fields.List(L"entries")) {
        for (std::size_t i = 0; i < entries->children.size(); ++i) {
            const Node& item = entries->children[i];
            const std::wstring itemPath = Join(path, L"entries[" + std::to_wstring(i + 1) + L"]");
            if (!item.IsTable()) {
                context.Warn(item, itemPath, L"expected table - ignored");
                continue;
            }
            Fields entryFields(item, itemPath, context);
            FilterEntry entry;
            entry.text = entryFields.String(L"text").value_or(L"");
            if (const auto mode = entryFields.Choice(L"mode", {L"regex", L"text"})) {
                entry.mode = *mode == 0 ? SearchMode::Regex : SearchMode::PlainText;
            }
            entry.caseInsensitive = entryFields.Bool(L"ignoreCase").value_or(false);
            entry.wholeWord = entryFields.Bool(L"wholeWord").value_or(false);
            entry.invert = entryFields.Bool(L"invert").value_or(false);
            entry.description = entryFields.String(L"description").value_or(L"");
            entryFields.Finish();
            if (entry.text.empty()) {
                context.Warn(item, itemPath, L"entry without text - ignored");
                continue;
            }
            // Wie der Favoriten-Dialog: ein ungueltiger Ausdruck wird nur
            // angezeigt, nicht abgelehnt.
            if (entry.mode == SearchMode::Regex) {
                if (const std::optional<std::wstring> problem = ValidateRegex(entry.text, entry.caseInsensitive)) {
                    context.Warn(item, itemPath, L"invalid regular expression (" + *problem + L")");
                }
            }
            group.entries.push_back(std::move(entry));
        }
    }
    fields.Finish();
    if (group.entries.empty()) {
        context.Warn(node, path, L"favorite without entries - ignored");
        return std::nullopt;
    }
    // [16]: hoechstens kMaxFilterExpressions Ausdruecke je Gruppe (8 Bit im
    // Ergebnisrecord) - weitere werden mit Warnung weggelassen.
    if (group.entries.size() > kMaxFilterExpressions) {
        context.Warn(node, path, L"favorite \"" + group.name + L"\" has " + std::to_wstring(group.entries.size()) +
                                     L" entries, only the first " + std::to_wstring(kMaxFilterExpressions) +
                                     L" are kept");
        group.entries.resize(kMaxFilterExpressions);
    }
    // [20] Regeln einer Scoped group - Verstoesse werden gemeldet (wie
    // ungueltige Ausdruecke), die Gruppe bleibt erhalten.
    if (group.IsScoped()) {
        if (const std::optional<ProgramProblem> problem = CheckFilterProgram(group.ToProgram())) {
            context.Warn(node, path,
                         L"favorite \"" + group.name + L"\": " +
                             (problem->index == static_cast<std::size_t>(-1)
                                  ? std::wstring()
                                  : L"entry " + std::to_wstring(problem->index + 1) + L": ") +
                             problem->message);
        }
    }
    return group;
}

std::optional<ConfigSet> ImportConfigSet(const Node& node, const std::wstring& path, Context& context) {
    if (!node.IsTable()) {
        context.Warn(node, path, std::wstring(L"expected table, found ") + node.TypeName() + L" - ignored");
        return std::nullopt;
    }
    Fields fields(node, path, context);
    ConfigSet set;
    set.id = Trim(fields.String(L"id").value_or(L""));
    set.description = fields.String(L"description").value_or(L"");
    if (set.IsDefault()) {
        set.name = kDefaultConfigSetId;
    } else {
        set.name = Trim(fields.String(L"name").value_or(L""));
        set.visible = fields.Bool(L"visible").value_or(true);
        set.patternEnabled = fields.Bool(L"patternEnabled").value_or(false);
        if (const auto mode = fields.Choice(L"patternMode", {L"glob", L"regex"})) {
            set.patternMode = *mode == 0 ? PatternMode::Glob : PatternMode::Regex;
        }
        set.pattern = fields.String(L"pattern").value_or(L"");
        DisplayDefaults& display = set.display;
        if (const auto face = fields.String(L"fontFace")) {
            display.fontFace = *face;
        }
        if (const auto size = fields.Int(L"fontSize")) {
            const std::int64_t clamped = std::clamp<std::int64_t>(*size, 4, 99);
            if (clamped != *size) {
                fields.Warn(L"fontSize", L"value " + std::to_wstring(*size) + L" outside 4 - 99, set to " +
                                             std::to_wstring(clamped));
            }
            display.fontPointSize = static_cast<int>(clamped);
        }
        display.decoration = fields.Decorations(L"decoration");
        display.foreground = fields.Color(L"foreground");
        display.background = fields.Color(L"background");
        if (const auto encoding = fields.String(L"encoding")) {
            display.encoding = ParseEncodingChoice(*encoding);
            if (!display.encoding) {
                fields.Warn(L"encoding", L"unknown encoding \"" + *encoding + L"\" - ignored");
            }
        }
        // [24] Phase 2
        if (const auto mode = fields.Choice(L"controlChars", {L"off", L"replacement", L"abbreviation"})) {
            display.controlChars = static_cast<specialchars::Mode>(*mode);
        }
        if (const auto replacement = fields.String(L"controlCharReplacement")) {
            if (specialchars::IsValidReplacement(*replacement)) {
                display.controlCharReplacement = *replacement;
            } else {
                fields.Warn(L"controlCharReplacement",
                            L"not exactly one visible character - ignored");
            }
        }
        display.showUnicodeFormatChars = fields.Bool(L"showUnicodeFormatChars");
        display.showTabArrows = fields.Bool(L"showTabArrows");
        display.showLineEnds = fields.Bool(L"showLineEnds");
    }
    if (const Node* rules = fields.List(L"rule")) {
        for (std::size_t i = 0; i < rules->children.size(); ++i) {
            if (auto rule = ImportRule(rules->children[i], Join(path, L"rule[" + std::to_wstring(i + 1) + L"]"),
                                       context)) {
                set.rules.push_back(std::move(*rule));
            }
        }
    }
    if (const Node* favorites = fields.List(L"favorite")) {
        for (std::size_t i = 0; i < favorites->children.size(); ++i) {
            if (auto favorite = ImportFavorite(favorites->children[i],
                                               Join(path, L"favorite[" + std::to_wstring(i + 1) + L"]"), context)) {
                set.favorites.push_back(std::move(*favorite));
            }
        }
    }
    fields.Finish();
    if (!set.IsDefault() && set.name.empty()) {
        context.Warn(node, path, L"configuration set without name - ignored");
        return std::nullopt;
    }
    // Wie der Dialog der Konfigurationssaetze: ein ungueltiges Muster wird
    // nicht aktiv uebernommen - es bleibt zum Korrigieren erhalten.
    if (!set.IsDefault() && set.patternEnabled) {
        if (ValidatePathPattern(set.patternMode, set.pattern)) {
            context.Warn(node, path, L"invalid name pattern \"" + set.pattern + L"\" - pattern disabled");
            set.patternEnabled = false;
        }
    }
    return set;
}

std::optional<FastOpenGroup> ImportFastOpenGroup(const Node& node, const std::wstring& path, const FILETIME& now,
                                                 Context& context) {
    if (!node.IsTable()) {
        context.Warn(node, path, std::wstring(L"expected table, found ") + node.TypeName() + L" - ignored");
        return std::nullopt;
    }
    Fields fields(node, path, context);
    FastOpenGroup group;
    group.id = Trim(fields.String(L"id").value_or(L""));
    group.name = TrimFastOpenName(fields.String(L"name").value_or(L""));
    group.description = fields.String(L"description").value_or(L"");
    group.enabled = fields.Bool(L"enabled").value_or(true);
    group.baseFolder = fields.String(L"baseFolder").value_or(L"");
    if (const Node* entries = fields.List(L"entries")) {
        for (std::size_t i = 0; i < entries->children.size(); ++i) {
            const Node& item = entries->children[i];
            const std::wstring itemPath = Join(path, L"entries[" + std::to_wstring(i + 1) + L"]");
            if (!item.IsTable()) {
                context.Warn(item, itemPath, L"expected table - ignored");
                continue;
            }
            Fields entryFields(item, itemPath, context);
            FastOpenEntry entry;
            if (const auto kind = entryFields.Choice(L"kind", {L"glob", L"regex"})) {
                entry.kind = *kind == 0 ? FastOpenEntry::Kind::Glob : FastOpenEntry::Kind::Regex;
            }
            entry.pattern = entryFields.String(L"pattern").value_or(L"");
            entry.folder = entryFields.String(L"folder").value_or(L"");
            entry.recursive = entryFields.Bool(L"recursive").value_or(false);
            if (const auto view = entryFields.Int(L"view")) {
                if (*view == 1 || *view == 2) {
                    entry.view = static_cast<int>(*view);
                } else {
                    context.Warn(item, Join(itemPath, L"view"), L"expected 1 or 2 - the first view is used");
                }
            }
            entryFields.Finish();
            group.entries.push_back(std::move(entry));
        }
    }
    fields.Finish();
    if (group.name.empty()) {
        context.Warn(node, path, L"Fast Open group without name - ignored");
        return std::nullopt;
    }
    // Wie der Fast-Open-Dialog: eine fehlerhafte Gruppe wird nicht aktiv
    // uebernommen - sie bleibt zum Korrigieren erhalten.
    if (group.enabled) {
        bool valid = !group.entries.empty() && CheckFastOpenFolder(group.baseFolder, now).Ok();
        for (const FastOpenEntry& entry : group.entries) {
            if (!valid) {
                break;
            }
            valid = !TrimFastOpenName(entry.pattern).empty() && CheckFastOpenPattern(entry.kind, entry.pattern, now).Ok();
            if (valid && entry.kind == FastOpenEntry::Kind::Regex) {
                valid = CheckFastOpenFolder(entry.folder, now).Ok();
            }
        }
        if (!valid) {
            context.Warn(node, path, L"group \"" + group.name + L"\" has invalid entries - group disabled");
            group.enabled = false;
        }
    }
    return group;
}

bool SameName(const std::wstring& a, const std::wstring& b) { return Lower(Trim(a)) == Lower(Trim(b)); }

}  // namespace

const wchar_t* AreaKey(Area area) {
    switch (area) {
        case Area::Options:
            return L"options";
        case Area::ConfigSets:
            return L"configSets";
        case Area::FastOpen:
            return L"fastOpen";
    }
    return L"";
}

cfg::Node BuildExportTree(const ExportContent& content, const std::vector<OptionSpec>& specs,
                          const ExportHeader& header) {
    Node root = Node::Table();
    if (header.comments) {
        root.comment = L"AVTail configuration (TOML 1.0, UTF-8).\n"
                       L"Comments are ignored on import. Strings in single quotes are not escaped.";
        if (!header.note.empty()) {
            root.comment += L"\n" + header.note;
        }
    }
    Node& file = root.Add(kFileKey, Node::Table());
    file.Add(L"formatVersion", Node::Integer(kFormatVersion));
    file.Add(L"program", Node::String(header.program));
    if (!header.timestamp.empty()) {
        file.Add(L"exported", Node::DateTime(header.timestamp));
    }
    Node& sections = file.Add(L"sections", Node::Array());
    if (content.options) {
        sections.Append(Node::String(AreaKey(Area::Options)));
        ExportOptions(root, *content.options, specs, header.comments);
    }
    if (content.configSets) {
        sections.Append(Node::String(AreaKey(Area::ConfigSets)));
        Node& sets = root.Add(kConfigSetKey, Node::Array());
        for (const ConfigSet& set : *content.configSets) {
            sets.Append(ExportConfigSet(set));
        }
        if (header.comments) {
            sets.comment = AreaComment(Area::ConfigSets);
        }
        if (sets.children.empty()) {
            // Eine leere Liste von Tabellen gaebe es in TOML nur als "[]" vor
            // allen Tabellen - der Bereich steht dann nur in "sections".
            root.children.pop_back();
        }
    }
    if (content.fastOpen) {
        sections.Append(Node::String(AreaKey(Area::FastOpen)));
        Node& groups = root.Add(kFastOpenKey, Node::Array());
        for (const FastOpenGroup& group : *content.fastOpen) {
            groups.Append(ExportFastOpenGroup(group));
        }
        if (header.comments) {
            groups.comment = AreaComment(Area::FastOpen);
        }
        if (groups.children.empty()) {
            root.children.pop_back();
        }
    }
    return root;
}

void MigrateTree(cfg::Node& /*root*/, std::int64_t /*fromVersion*/) {
    // Version 1 ist die erste - noch nichts zu migrieren.
}

bool ParseImport(const cfg::Node& source, const std::vector<OptionSpec>& specs, const NewIdFunction& newId,
                 const FILETIME& now, ImportData& data, std::wstring& error) {
    data = ImportData{};
    Context context(data.warnings);
    Node root = source;
    data.formatVersion = 0;
    if (const Node* file = root.Find(kFileKey); file && file->IsTable()) {
        Fields fields(*file, kFileKey, context);
        const Node* version = fields.Raw(L"formatVersion");
        if (version && version->type != NodeType::Integer) {
            error = L"The format version is not a number.";
            return false;
        }
        data.formatVersion = version ? version->integer : 0;
        data.program = fields.String(L"program").value_or(L"");
        if (const Node* exported = fields.Raw(L"exported")) {
            data.exported = exported->text;
        }
        // Bereiche ohne Eintraege stehen nur hier (BuildExportTree).
        if (const Node* sections = fields.List(L"sections")) {
            for (const Node& item : sections->children) {
                if (item.type != NodeType::String) {
                    continue;
                }
                if (item.text == AreaKey(Area::ConfigSets)) {
                    data.hasConfigSets = true;
                } else if (item.text == AreaKey(Area::FastOpen)) {
                    data.hasFastOpen = true;
                } else if (item.text == AreaKey(Area::Options)) {
                    data.hasOptions = true;
                }
            }
        }
        fields.Finish();
    }
    if (data.formatVersion == 0) {
        data.warnings.push_back(L"file.formatVersion: missing - version " + std::to_wstring(kFormatVersion) +
                                L" assumed");
        data.formatVersion = kFormatVersion;
    }
    if (data.formatVersion > kFormatVersion) {
        error = L"The file has format version " + std::to_wstring(data.formatVersion) +
                L"; this version of AVTail supports up to version " + std::to_wstring(kFormatVersion) +
                L". It was created by a newer version of AVTail.";
        return false;
    }
    if (data.formatVersion < 1) {
        error = L"Invalid format version " + std::to_wstring(data.formatVersion) + L".";
        return false;
    }
    if (data.formatVersion < kFormatVersion) {
        MigrateTree(root, data.formatVersion);
    }

    for (const Node& child : root.children) {
        if (child.key == kFileKey) {
            if (!child.IsTable()) {
                context.Warn(child, child.key, L"expected table - ignored");
            }
        } else if (child.key == kOptionsKey) {
            if (!child.IsTable()) {
                context.Warn(child, child.key, L"expected table - ignored");
                continue;
            }
            data.hasOptions = true;
            ImportOptionTable(child, L"", specs, context, data.options);
        } else if (child.key == kConfigSetKey) {
            if (!child.IsArray()) {
                context.Warn(child, child.key, L"expected list of tables ([[configSet]]) - ignored");
                continue;
            }
            data.hasConfigSets = true;
            std::set<std::wstring> ids;
            bool hasDefault = false;
            for (std::size_t i = 0; i < child.children.size(); ++i) {
                const std::wstring path = std::wstring(kConfigSetKey) + L"[" + std::to_wstring(i + 1) + L"]";
                std::optional<ConfigSet> set = ImportConfigSet(child.children[i], path, context);
                if (!set) {
                    continue;
                }
                if (set->IsDefault()) {
                    if (hasDefault) {
                        context.Warn(child.children[i], path, L"second [default] configuration set - ignored");
                        continue;
                    }
                    hasDefault = true;
                    data.configSets.insert(data.configSets.begin(), std::move(*set));
                    continue;
                }
                const bool nameTaken = std::any_of(data.configSets.begin(), data.configSets.end(),
                                                   [&set](const ConfigSet& other) {
                                                       return !other.IsDefault() && SameName(other.name, set->name);
                                                   });
                if (nameTaken) {
                    context.Warn(child.children[i], path,
                                 L"configuration set \"" + set->name + L"\" appears twice - ignored");
                    continue;
                }
                if (set->id.empty() || ids.count(set->id) != 0) {
                    set->id = newId();
                }
                ids.insert(set->id);
                data.configSets.push_back(std::move(*set));
            }
            if (DeduplicateEntryIds(data.configSets, newId)) {
                data.warnings.push_back(L"configSet: missing or duplicate ids of rules/favorites replaced");
            }
        } else if (child.key == kFastOpenKey) {
            if (!child.IsArray()) {
                context.Warn(child, child.key, L"expected list of tables ([[fastOpenGroup]]) - ignored");
                continue;
            }
            data.hasFastOpen = true;
            std::set<std::wstring> ids;
            for (std::size_t i = 0; i < child.children.size(); ++i) {
                const std::wstring path = std::wstring(kFastOpenKey) + L"[" + std::to_wstring(i + 1) + L"]";
                std::optional<FastOpenGroup> group = ImportFastOpenGroup(child.children[i], path, now, context);
                if (!group) {
                    continue;
                }
                if (FindFastOpenGroupByName(data.fastOpen, group->name) >= 0) {
                    context.Warn(child.children[i], path,
                                 L"Fast Open group \"" + group->name + L"\" appears twice - ignored");
                    continue;
                }
                if (group->id.empty() || ids.count(group->id) != 0) {
                    group->id = newId();
                }
                ids.insert(group->id);
                data.fastOpen.push_back(std::move(*group));
            }
        } else {
            context.Warn(child, child.key, L"unknown section - ignored");
        }
    }
    if (!data.hasOptions && !data.hasConfigSets && !data.hasFastOpen) {
        error = L"The file contains no AVTail configuration (no [options], [[configSet]] or [[fastOpenGroup]]).";
        return false;
    }
    return true;
}

int ApplyOptions(SettingsValues& current, const SettingsValues& imported) {
    int changed = 0;
    for (const auto& [key, value] : imported) {
        std::wstring& slot = current[key];
        if (slot != value) {
            slot = value;
            ++changed;
        }
    }
    return changed;
}

namespace {

// Neue Ids fuer lokale Eintraege, deren Id schon vergeben ist; die
// Zuordnung (alter Satz, alte Id) -> neue Id fuer die Referenzen.
template <typename Entry>
void RenewCollidingIds(std::vector<Entry>& entries, const std::wstring& originalSetId, std::set<std::wstring>& used,
                       std::map<std::pair<std::wstring, std::wstring>, std::wstring>& renamed,
                       const NewIdFunction& newId, int& count) {
    for (Entry& entry : entries) {
        if (entry.IsReference()) {
            continue;
        }
        if (used.count(entry.id) != 0) {
            std::wstring id = newId();
            renamed[{originalSetId, entry.id}] = id;
            entry.id = std::move(id);
            ++count;
        }
        used.insert(entry.id);
    }
}

template <typename Entry>
void RewriteReferences(std::vector<Entry>& entries, const std::map<std::wstring, std::wstring>& setIds,
                       const std::map<std::pair<std::wstring, std::wstring>, std::wstring>& entryIds) {
    for (Entry& entry : entries) {
        if (!entry.IsReference()) {
            continue;
        }
        const std::wstring originalSet = entry.refSet;
        if (const auto it = entryIds.find({originalSet, entry.id}); it != entryIds.end()) {
            entry.id = it->second;
        }
        if (const auto it = setIds.find(originalSet); it != setIds.end()) {
            entry.refSet = it->second;
        }
    }
}

template <typename Entry>
void CollectIds(const std::vector<Entry>& entries, std::set<std::wstring>& ids) {
    for (const Entry& entry : entries) {
        if (!entry.IsReference()) {
            ids.insert(entry.id);
        }
    }
}

void FinishConfigSets(std::vector<ConfigSet>& sets, const NewIdFunction& newId, ApplyStats& stats) {
    if (DeduplicateEntryIds(sets, newId)) {
        stats.warnings.push_back(L"duplicate ids of rules/favorites replaced by new ones");
    }
    stats.droppedReferences = RefreshReferences(sets);
    if (stats.droppedReferences > 0) {
        stats.warnings.push_back(std::to_wstring(stats.droppedReferences) +
                                 L" reference(s) without an original removed");
    }
}

}  // namespace

ApplyStats ApplyConfigSets(std::vector<ConfigSet>& current, std::vector<ConfigSet> imported, ImportMode mode,
                           const ConflictResolver& resolve, const RenameFunction& rename,
                           const NewIdFunction& newId) {
    ApplyStats stats;
    if (mode == ImportMode::Replace) {
        std::vector<ConfigSet> result;
        const auto importedDefault =
            std::find_if(imported.begin(), imported.end(), [](const ConfigSet& set) { return set.IsDefault(); });
        if (importedDefault != imported.end()) {
            result.push_back(std::move(*importedDefault));
        } else {
            const int index = FindConfigSet(current, kDefaultConfigSetId);
            result.push_back(index >= 0 ? current[static_cast<std::size_t>(index)] : MakeDefaultConfigSet());
        }
        for (ConfigSet& set : imported) {
            if (!set.id.empty() && !set.IsDefault()) {
                result.push_back(std::move(set));
                ++stats.added;
            }
        }
        if (importedDefault != imported.end()) {
            ++stats.added;
        }
        current = std::move(result);
        FinishConfigSets(current, newId, stats);
        return stats;
    }

    // Zusammenfuehren. Erst entscheiden, wohin jeder Satz geht.
    struct Plan {
        ConfigSet set;
        std::wstring originalId;
        int target = -1;  // Index in `current`, der ueberschrieben wird; -1 = neu.
    };
    std::vector<Plan> plans;
    std::map<std::wstring, std::wstring> setIds;  // Id in der Datei -> Id danach.
    std::set<std::wstring> setIdsInUse;
    for (const ConfigSet& set : current) {
        setIdsInUse.insert(set.id);
    }
    std::set<int> overwritten;
    for (ConfigSet& set : imported) {
        Plan plan;
        plan.originalId = set.id;
        bool renamed = false;
        int conflict = -1;
        if (set.IsDefault()) {
            conflict = FindConfigSet(current, kDefaultConfigSetId);
        } else {
            for (std::size_t i = 0; i < current.size(); ++i) {
                if (!current[i].IsDefault() && SameName(current[i].name, set.name)) {
                    conflict = static_cast<int>(i);
                    break;
                }
            }
        }
        if (conflict >= 0 && overwritten.count(conflict) == 0) {
            const ConflictChoice choice = resolve(Area::ConfigSets, set.name);
            if (choice == ConflictChoice::Skip) {
                ++stats.skipped;
                continue;
            }
            if (choice == ConflictChoice::Overwrite) {
                plan.target = conflict;
                overwritten.insert(conflict);
                const std::wstring& targetId = current[static_cast<std::size_t>(conflict)].id;
                if (targetId != set.id) {
                    setIds[set.id] = targetId;
                }
                set.id = targetId;
                if (!set.IsDefault()) {
                    set.name = current[static_cast<std::size_t>(conflict)].name;
                }
                ++stats.overwritten;
            } else {
                // Umbenennen; [default] wird dabei ein gewoehnlicher Satz.
                const std::wstring base = set.IsDefault() ? std::wstring(kDefaultConfigSetId) : Trim(set.name);
                std::vector<ConfigSet> taken = current;
                for (const Plan& other : plans) {
                    taken.push_back(other.set);
                }
                set.name = UniqueConfigSetName(taken, [&rename, &base](int n) { return rename(base, n); });
                if (set.IsDefault()) {
                    set.id.clear();
                }
                renamed = true;
                ++stats.renamed;
            }
        } else if (conflict >= 0) {
            ++stats.skipped;  // derselbe Satz kam schon einmal - nicht moeglich nach ParseImport.
            continue;
        }
        if (plan.target < 0) {
            if (set.id.empty() || setIdsInUse.count(set.id) != 0) {
                std::wstring id = newId();
                if (!plan.originalId.empty()) {
                    setIds[plan.originalId] = id;
                }
                set.id = std::move(id);
                ++stats.newIds;
            }
            if (!renamed) {
                ++stats.added;
            }
        }
        setIdsInUse.insert(set.id);
        plan.set = std::move(set);
        plans.push_back(std::move(plan));
    }

    // Eintrags-Ids: eindeutig gegenueber den bleibenden Saetzen.
    std::set<std::wstring> ruleIds;
    std::set<std::wstring> favoriteIds;
    for (std::size_t i = 0; i < current.size(); ++i) {
        if (overwritten.count(static_cast<int>(i)) == 0) {
            CollectIds(current[i].rules, ruleIds);
            CollectIds(current[i].favorites, favoriteIds);
        }
    }
    std::map<std::pair<std::wstring, std::wstring>, std::wstring> ruleRenames;
    std::map<std::pair<std::wstring, std::wstring>, std::wstring> favoriteRenames;
    for (Plan& plan : plans) {
        RenewCollidingIds(plan.set.rules, plan.originalId, ruleIds, ruleRenames, newId, stats.newIds);
        RenewCollidingIds(plan.set.favorites, plan.originalId, favoriteIds, favoriteRenames, newId, stats.newIds);
    }
    for (Plan& plan : plans) {
        RewriteReferences(plan.set.rules, setIds, ruleRenames);
        RewriteReferences(plan.set.favorites, setIds, favoriteRenames);
    }
    for (Plan& plan : plans) {
        if (plan.target >= 0) {
            current[static_cast<std::size_t>(plan.target)] = std::move(plan.set);
        } else {
            current.push_back(std::move(plan.set));
        }
    }
    FinishConfigSets(current, newId, stats);
    return stats;
}

ApplyStats ApplyFastOpenGroups(std::vector<FastOpenGroup>& current, std::vector<FastOpenGroup> imported,
                               ImportMode mode, const ConflictResolver& resolve, const RenameFunction& rename,
                               const NewIdFunction& newId) {
    ApplyStats stats;
    if (mode == ImportMode::Replace) {
        current = std::move(imported);
        std::set<std::wstring> ids;
        for (FastOpenGroup& group : current) {
            if (group.id.empty() || ids.count(group.id) != 0) {
                group.id = newId();
                ++stats.newIds;
            }
            ids.insert(group.id);
        }
        stats.added = static_cast<int>(current.size());
        return stats;
    }
    std::set<int> overwritten;
    for (FastOpenGroup& group : imported) {
        const int conflict = FindFastOpenGroupByName(current, group.name);
        if (conflict >= 0) {
            if (overwritten.count(conflict) != 0) {
                ++stats.skipped;
                continue;
            }
            const ConflictChoice choice = resolve(Area::FastOpen, group.name);
            if (choice == ConflictChoice::Skip) {
                ++stats.skipped;
                continue;
            }
            if (choice == ConflictChoice::Overwrite) {
                FastOpenGroup& target = current[static_cast<std::size_t>(conflict)];
                group.id = target.id;
                group.name = target.name;
                target = std::move(group);
                overwritten.insert(conflict);
                ++stats.overwritten;
                continue;
            }
            const std::wstring base = TrimFastOpenName(group.name);
            group.name = UniqueFastOpenName(current, [&rename, &base](int n) { return rename(base, n); });
            ++stats.renamed;
        } else {
            ++stats.added;
        }
        if (group.id.empty() || FindFastOpenGroupById(current, group.id) >= 0) {
            group.id = newId();
            ++stats.newIds;
        }
        current.push_back(std::move(group));
    }
    return stats;
}

// --- State-Datei ---

namespace {

constexpr std::int64_t kStateFormatVersion = 1;
constexpr wchar_t kRecentFilesKey[] = L"recentFiles";
constexpr wchar_t kFilterHistoryKey[] = L"filterHistory";
constexpr wchar_t kHighlightHistoryKey[] = L"highlightHistory";
constexpr wchar_t kOptionsDialogKey[] = L"optionsDialog";

void ExportHistory(Node& root, const wchar_t* key, const std::vector<FilterGroup>& groups) {
    if (groups.empty()) {
        return;  // Leere Liste von Tabellen: Bereich fehlt = leer.
    }
    Node& list = root.Add(key, Node::Array());
    for (const FilterGroup& group : groups) {
        if (!group.IsReference()) {
            list.Append(ExportFavorite(group));
        }
    }
}

std::vector<FilterGroup> ImportHistory(const Node& node, Context& context) {
    std::vector<FilterGroup> groups;
    if (!node.IsArray()) {
        context.Warn(node, node.key, L"expected list of tables - ignored");
        return groups;
    }
    for (std::size_t i = 0; i < node.children.size(); ++i) {
        const std::wstring path = node.key + L"[" + std::to_wstring(i + 1) + L"]";
        std::optional<FilterGroup> group = ImportFavorite(node.children[i], path, context);
        if (!group) {
            continue;
        }
        if (group->IsReference()) {
            context.Warn(node.children[i], path, L"reference in a history - ignored");
            continue;
        }
        groups.push_back(std::move(*group));
    }
    return groups;
}

}  // namespace

cfg::Node BuildStateTree(const StateData& data, const ExportHeader& header) {
    Node root = Node::Table();
    if (header.comments) {
        root.comment = L"AVTail session state (TOML 1.0, UTF-8): histories, recent files, dialog state.\n"
                       L"Written by AVTail on every change - not meant for editing.";
    }
    Node& file = root.Add(kFileKey, Node::Table());
    file.Add(L"formatVersion", Node::Integer(kStateFormatVersion));
    file.Add(L"program", Node::String(header.program));
    if (!header.timestamp.empty()) {
        file.Add(L"written", Node::DateTime(header.timestamp));
    }
    if (data.hasOptionsDialog) {
        Node& dialog = root.Add(kOptionsDialogKey, Node::Table());
        dialog.Add(L"searchMode", Node::String(SearchModeName(data.searchMode)));
        dialog.Add(L"hideNonMatches", Node::Boolean(data.hideNonMatches));
    }
    if (data.hasRecentFiles) {
        Node& recent = root.Add(kRecentFilesKey, Node::Table());
        Node& paths = recent.Add(L"paths", Node::Array());
        for (const std::wstring& path : data.recentFiles) {
            paths.Append(Node::String(path));
        }
    }
    if (data.hasFilterHistory) {
        ExportHistory(root, kFilterHistoryKey, data.filterHistory);
    }
    if (data.hasHighlightHistory) {
        ExportHistory(root, kHighlightHistoryKey, data.highlightHistory);
    }
    return root;
}

bool ParseState(const cfg::Node& root, StateData& data, std::wstring& error) {
    data = StateData{};
    Context context(data.warnings);
    for (const Node& child : root.children) {
        if (child.key == kFileKey) {
            if (!child.IsTable()) {
                context.Warn(child, child.key, L"expected table - ignored");
                continue;
            }
            Fields fields(child, kFileKey, context);
            const Node* version = fields.Raw(L"formatVersion");
            if (version && version->type == NodeType::Integer && version->integer > kStateFormatVersion) {
                error = L"The state file has format version " + std::to_wstring(version->integer) +
                        L"; this version of AVTail supports up to version " + std::to_wstring(kStateFormatVersion) +
                        L".";
                return false;
            }
            fields.Raw(L"program");
            fields.Raw(L"written");
            fields.Finish();
        } else if (child.key == kRecentFilesKey) {
            if (!child.IsTable()) {
                context.Warn(child, child.key, L"expected table - ignored");
                continue;
            }
            Fields fields(child, kRecentFilesKey, context);
            data.hasRecentFiles = true;
            if (const Node* paths = fields.List(L"paths")) {
                for (const Node& item : paths->children) {
                    if (item.type == NodeType::String && !item.text.empty()) {
                        data.recentFiles.push_back(item.text);
                    } else {
                        context.Warn(item, L"recentFiles.paths", L"expected non-empty string - ignored");
                    }
                }
            }
            fields.Finish();
        } else if (child.key == kFilterHistoryKey) {
            data.hasFilterHistory = true;
            data.filterHistory = ImportHistory(child, context);
        } else if (child.key == kHighlightHistoryKey) {
            data.hasHighlightHistory = true;
            data.highlightHistory = ImportHistory(child, context);
        } else if (child.key == kOptionsDialogKey) {
            if (!child.IsTable()) {
                context.Warn(child, child.key, L"expected table - ignored");
                continue;
            }
            Fields fields(child, kOptionsDialogKey, context);
            data.hasOptionsDialog = true;
            if (const auto mode = fields.String(L"searchMode")) {
                if (const auto parsed = ParseSearchMode(*mode)) {
                    data.searchMode = *parsed;
                } else {
                    context.Warn(child, L"optionsDialog.searchMode", L"unknown value \"" + *mode + L"\" - ignored");
                }
            }
            data.hideNonMatches = fields.Bool(L"hideNonMatches").value_or(true);
            fields.Finish();
        } else {
            context.Warn(child, child.key, L"unknown key - ignored");
        }
    }
    return true;
}

namespace {

bool Digits(const std::wstring& text, std::size_t pos, std::size_t count, int& value) {
    if (pos + count > text.size()) {
        return false;
    }
    value = 0;
    for (std::size_t i = pos; i < pos + count; ++i) {
        if (text[i] < L'0' || text[i] > L'9') {
            return false;
        }
        value = value * 10 + (text[i] - L'0');
    }
    return true;
}

}  // namespace

std::optional<TimestampParts> ParseTimestamp(const std::wstring& text) {
    TimestampParts parts;
    // YYYY-MM-DD(T|t| )HH:MM:SS
    if (text.size() < 19 || text[4] != L'-' || text[7] != L'-' || text[13] != L':' || text[16] != L':' ||
        (text[10] != L'T' && text[10] != L't' && text[10] != L' ')) {
        return std::nullopt;
    }
    if (!Digits(text, 0, 4, parts.year) || !Digits(text, 5, 2, parts.month) || !Digits(text, 8, 2, parts.day) ||
        !Digits(text, 11, 2, parts.hour) || !Digits(text, 14, 2, parts.minute) ||
        !Digits(text, 17, 2, parts.second)) {
        return std::nullopt;
    }
    if (parts.month < 1 || parts.month > 12 || parts.day < 1 || parts.day > 31 || parts.hour > 23 ||
        parts.minute > 59 || parts.second > 60) {
        return std::nullopt;
    }
    std::size_t pos = 19;
    if (pos < text.size() && text[pos] == L'.') {
        ++pos;
        const std::size_t start = pos;
        while (pos < text.size() && text[pos] >= L'0' && text[pos] <= L'9') {
            ++pos;
        }
        if (pos == start) {
            return std::nullopt;
        }
    }
    if (pos == text.size()) {
        return parts;  // lokale Zeit.
    }
    if ((text[pos] == L'Z' || text[pos] == L'z') && pos + 1 == text.size()) {
        parts.offsetMinutes = 0;
        return parts;
    }
    int hours = 0;
    int minutes = 0;
    if ((text[pos] != L'+' && text[pos] != L'-') || pos + 6 != text.size() || text[pos + 3] != L':' ||
        !Digits(text, pos + 1, 2, hours) || !Digits(text, pos + 4, 2, minutes) || hours > 23 || minutes > 59) {
        return std::nullopt;
    }
    parts.offsetMinutes = (text[pos] == L'-' ? -1 : 1) * (hours * 60 + minutes);
    return parts;
}

}  // namespace avtail::exchange
