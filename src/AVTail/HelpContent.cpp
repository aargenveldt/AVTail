#include "HelpContent.h"

#include <memory>

#include "Logging.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

std::wstring LoadUtf8Resource(HINSTANCE instance, int id) {
    HRSRC resource = FindResourceW(instance, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!resource) {
        return {};
    }
    const DWORD size = SizeofResource(instance, resource);
    HGLOBAL loaded = LoadResource(instance, resource);
    const char* data = loaded ? static_cast<const char*>(LockResource(loaded)) : nullptr;
    if (!data || size == 0) {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, 0, data, static_cast<int>(size), nullptr, 0);
    std::wstring text(static_cast<std::size_t>(length > 0 ? length : 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, data, static_cast<int>(size), text.data(), length);
    return text;
}

}  // namespace

std::wstring GeneratedHelpText(const std::wstring& name) {
    if (name == L"command-line") {
        // Derselbe Text wie --help/--help-panel ([19]) - eine Quelle.
        std::wstring text = LoadStr(IDS_CMD_HELP);
        while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r')) {
            text.pop_back();
        }
        return L"```\n" + text + L"\n```\n";
    }
    return {};
}

const help::Document& GetHelpDocument(HINSTANCE instance) {
    static std::unique_ptr<help::Document> document;
    if (!document) {
        const std::wstring source = LoadUtf8Resource(instance, IDR_HELP_CONTENT);
        document = std::make_unique<help::Document>(
            help::Parse(help::ExpandGenerated(source, &GeneratedHelpText)));
        AVTAIL_LOG_INF(L"Help content loaded: " + std::to_wstring(document->topics.size()) + L" topics, " +
                       std::to_wstring(source.size()) + L" characters");
        for (const std::wstring& problem : document->problems) {
            AVTAIL_LOG_WRN(L"Help content: " + problem);
        }
    }
    return *document;
}

}  // namespace avtail
