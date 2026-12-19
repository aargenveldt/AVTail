// Smoke-Tests der Bausteine des Konfigurationsdialogs ([14]).
#include <string>
#include <vector>

#include "SettingsModel.h"
#include "SmokeTests.h"

namespace avtail {

namespace {

bool ExpectText(std::vector<std::wstring>& log, const wchar_t* what, const std::wstring& actual,
                const std::wstring& expected) {
    if (actual == expected) {
        return true;
    }
    log.push_back(std::wstring(L"  FAIL ") + what + L": got \"" + actual + L"\", expected \"" + expected + L"\"");
    return false;
}

bool ExpectFlag(std::vector<std::wstring>& log, const wchar_t* what, bool actual, bool expected) {
    return ExpectText(log, what, actual ? L"true" : L"false", expected ? L"true" : L"false");
}

}  // namespace

bool RunSettingsModelSmokeTest(std::vector<std::wstring>& log) {
    log.push_back(L"[SettingsModel]");
    bool ok = true;

    // Suchfilter: die Beispiele aus [14].
    const auto matches = [](const wchar_t* text, const wchar_t* query, SettingsSearchMode mode) {
        return SearchMatches(text, SearchTerms(query, mode), mode);
    };
    using Mode = SettingsSearchMode;
    ok &= ExpectFlag(log, L"or: one word", matches(L"Hallo du", L"Hallo Welt", Mode::AnyWord), true);
    ok &= ExpectFlag(log, L"or: none", matches(L"Guten Tag", L"Hallo Welt", Mode::AnyWord), false);
    ok &= ExpectFlag(log, L"and: both, any order", matches(L"Welt, Hallo", L"Hallo Welt", Mode::AllWords), true);
    ok &= ExpectFlag(log, L"and: one missing", matches(L"Hallo du", L"Hallo Welt", Mode::AllWords), false);
    ok &= ExpectFlag(log, L"exact: phrase", matches(L"Sag Hallo Welt!", L"Hallo Welt", Mode::Exact), true);
    ok &= ExpectFlag(log, L"exact: not adjacent", matches(L"Welt, Hallo", L"Hallo Welt", Mode::Exact), false);
    ok &= ExpectFlag(log, L"case-insensitive", matches(L"FOLLOW Tail", L"follow tail", Mode::Exact), true);
    ok &= ExpectFlag(log, L"fragment", matches(L"Highlighting", L"light", Mode::AnyWord), true);
    ok &= ExpectFlag(log, L"empty query matches", matches(L"x", L"   ", Mode::AllWords), true);
    ok &= ExpectText(log, L"terms dedup", std::to_wstring(SearchTerms(L"a  b a", Mode::AnyWord).size()), L"2");
    ok &= ExpectText(log, L"mode name", SearchModeName(*ParseSearchMode(L" ALL ")), L"all");

    // Zahlen und Farben.
    ok &= ExpectFlag(log, L"int ok", ParseIntInRange(L" 42 ", 0, 100).value_or(-1) == 42, true);
    ok &= ExpectFlag(log, L"int below", ParseIntInRange(L"3", 4, 99).has_value(), false);
    ok &= ExpectFlag(log, L"int above", ParseIntInRange(L"100", 4, 99).has_value(), false);
    ok &= ExpectFlag(log, L"int negative", ParseIntInRange(L"-5", -10, 0).value_or(0) == -5, true);
    ok &= ExpectFlag(log, L"int text", ParseIntInRange(L"1x", 0, 99).has_value(), false);
    ok &= ExpectFlag(log, L"int empty", ParseIntInRange(L"", 0, 99).has_value(), false);
    ok &= ExpectText(log, L"color round trip", ColorText(*ParseColorText(L"#4caf50")), L"#4CAF50");
    ok &= ExpectFlag(log, L"color layout", *ParseColorText(L"#FF0000") == 0x0000FFu, true);
    ok &= ExpectFlag(log, L"color invalid", ParseColorText(L"#12345").has_value(), false);

    // Symbolleiste.
    const ToolbarLayout standard = DefaultToolbarLayout();
    const std::wstring serialized = SerializeToolbarLayout(standard);
    ok &= ExpectText(log, L"default layout",
                     serialized,
                     L"Open:both;Close:both;|;FollowTail:both;|;Filter:both;WordWrap:both;Highlighting:both;|;"
                     L"ConfigSet;Encoding;FontBigger:icon;FontSmaller:icon;SpacingBigger:icon;SpacingSmaller:icon;"
                     L"Reset:icon;|;Path:spring");
    ok &= ExpectFlag(log, L"round trip", *ParseToolbarLayout(serialized) == standard, true);
    const std::vector<ToolbarItem> pool = ToolbarPool(standard);
    ok &= ExpectText(log, L"default pool",
                     pool.size() == 3 ? std::wstring(ToolbarItemName(pool[0])) + L"," + ToolbarItemName(pool[1]) +
                                            L"," + ToolbarItemName(pool[2])
                                      : std::to_wstring(pool.size()),
                     L"FontFace,FontSize,SpecialChars");
    const std::optional<ToolbarLayout> parsed = ParseToolbarLayout(L"open:text;bogus;Open:icon;|;|;path:250;Reset");
    ok &= ExpectText(log, L"parse: duplicates and unknown dropped",
                     parsed ? SerializeToolbarLayout(*parsed) : L"<none>", L"Open:text;|;|;Path:250;Reset:both");
    ok &= ExpectText(log, L"parse: width out of range = spring",
                     SerializeToolbarLayout(ParseToolbarLayout(L"Path:5").value_or(ToolbarLayout{})), L"Path:spring");
    ok &= ExpectFlag(log, L"parse: garbage", ParseToolbarLayout(L"x;y").has_value(), false);
    ok &= ExpectFlag(log, L"parse: empty text = default", ParseToolbarLayout(L"").has_value(), false);
    ok &= ExpectFlag(log, L"empty layout round trip",
                     ParseToolbarLayout(SerializeToolbarLayout({})).value_or(standard).empty(), true);
    ok &= ExpectText(log, L"label cycle", ButtonLabelName(NextButtonLabel(NextButtonLabel(ButtonLabel::Icon))),
                     L"both");

    log.push_back(ok ? L"  OK" : L"  FAILED");
    return ok;
}

}  // namespace avtail
