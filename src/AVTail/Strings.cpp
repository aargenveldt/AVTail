#include "Strings.h"

#include <vector>

namespace avtail {

std::wstring LoadStr(UINT id) {
    // nBufferMax == 0: LoadStringW liefert einen Zeiger direkt in die
    // (schreibgeschuetzte) Ressource samt Laenge - keine Puffergroesse zu
    // raten, keine Kuerzung langer Texte.
    const wchar_t* text = nullptr;
    const int length = LoadStringW(GetModuleHandleW(nullptr), id, reinterpret_cast<LPWSTR>(&text), 0);
    return length > 0 ? std::wstring(text, static_cast<std::size_t>(length)) : std::wstring();
}

std::wstring FormatStr(UINT id, const std::wstring& argument) {
    const std::wstring format = LoadStr(id);
    std::vector<wchar_t> buffer(format.size() + argument.size() + 1);
    swprintf_s(buffer.data(), buffer.size(), format.c_str(), argument.c_str());
    return buffer.data();
}

}  // namespace avtail
