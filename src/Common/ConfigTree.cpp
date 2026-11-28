#include "ConfigTree.h"

#include <windows.h>

#include <utility>

namespace avtail::cfg {

Node Node::Table() {
    Node node;
    node.type = NodeType::Table;
    return node;
}

Node Node::Array() {
    Node node;
    node.type = NodeType::Array;
    return node;
}

Node Node::String(std::wstring value) {
    Node node;
    node.type = NodeType::String;
    node.text = std::move(value);
    return node;
}

Node Node::Integer(std::int64_t value) {
    Node node;
    node.type = NodeType::Integer;
    node.integer = value;
    return node;
}

Node Node::Boolean(bool value) {
    Node node;
    node.type = NodeType::Boolean;
    node.boolean = value;
    return node;
}

Node Node::DateTime(std::wstring value) {
    Node node;
    node.type = NodeType::DateTime;
    node.text = std::move(value);
    return node;
}

bool Node::IsArrayOfTables() const {
    if (type != NodeType::Array || children.empty()) {
        return false;
    }
    for (const Node& child : children) {
        if (!child.IsTable()) {
            return false;
        }
    }
    return true;
}

Node& Node::Add(const std::wstring& name, Node value) {
    value.key = name;
    children.push_back(std::move(value));
    return children.back();
}

Node& Node::Append(Node value) {
    value.key.clear();
    children.push_back(std::move(value));
    return children.back();
}

const Node* Node::Find(const std::wstring& name) const {
    if (type != NodeType::Table) {
        return nullptr;
    }
    for (const Node& child : children) {
        if (child.key == name) {
            return &child;
        }
    }
    return nullptr;
}

Node* Node::Find(const std::wstring& name) {
    return const_cast<Node*>(static_cast<const Node&>(*this).Find(name));
}

const wchar_t* Node::TypeName() const {
    switch (type) {
        case NodeType::Table:
            return L"table";
        case NodeType::Array:
            return L"list";
        case NodeType::String:
            return L"string";
        case NodeType::Integer:
            return L"integer";
        case NodeType::Float:
            return L"floating point number";
        case NodeType::Boolean:
            return L"boolean";
        case NodeType::DateTime:
            return L"date/time";
    }
    return L"value";
}

std::string WideToUtf8(std::wstring_view text) {
    if (text.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0,
                                         nullptr, nullptr);
    std::string result(static_cast<std::size_t>(size > 0 ? size : 0), '\0');
    if (size > 0) {
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size, nullptr,
                            nullptr);
    }
    return result;
}

std::wstring Utf8ToWide(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring result(static_cast<std::size_t>(size > 0 ? size : 0), L'\0');
    if (size > 0) {
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size);
    }
    return result;
}

}  // namespace avtail::cfg
