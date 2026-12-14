// The environment a game gets from the host.
#pragma once

#include <cstddef>
#include <cwctype>
#include <string>
#include <utility>
#include <vector>

namespace pv::platform {

using GameVariables = std::vector<std::pair<std::wstring, std::wstring>>;

// A copy of an environment block without the variables earlier versions of the app gave
// their games (PSR_*, RECOMP_*), plus `extra`: a game only gets what the host gives it.
inline std::vector<wchar_t> game_environment(const wchar_t* block, const GameVariables& extra = {}) {
    auto starts = [](const std::wstring& entry, const std::wstring& prefix) {
        if (entry.size() < prefix.size()) return false;
        for (size_t i = 0; i < prefix.size(); i++)
            if ((wchar_t)std::towupper(entry[i]) != prefix[i]) return false;
        return true;
    };
    std::vector<wchar_t> out;
    while (*block) {
        const std::wstring entry(block);
        block += entry.size() + 1;
        if (starts(entry, L"PSR_") || starts(entry, L"RECOMP_")) continue;
        out.insert(out.end(), entry.begin(), entry.end());
        out.push_back(L'\0');
    }
    for (const auto& [name, value] : extra) {
        const std::wstring entry = name + L"=" + value;
        out.insert(out.end(), entry.begin(), entry.end());
        out.push_back(L'\0');
    }
    if (out.empty()) out.push_back(L'\0');
    out.push_back(L'\0');
    return out;
}

} // namespace pv::platform
