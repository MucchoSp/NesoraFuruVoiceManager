// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace nesora::styles {
namespace fs = std::filesystem;

template<class Json>
std::string Text(const Json& object, const char* key)
{
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->template get<std::string>() : std::string{};
}

inline nlohmann::json Metadata(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input) return {};
    return nlohmann::json::parse(input, nullptr, false);
}

template<class Json>
std::string Label(const Json& voice, const fs::path& folder)
{
    auto label = Text(voice, "styleName");
    if (label.empty()) label = folder.filename() == "default" ? "通常" : folder.filename().u8string();
    return label;
}

inline std::vector<fs::path> List(const fs::path& character)
{
    const auto id = Text(Metadata(character / "profile.json"), "defaultVoiceId");
    std::vector<fs::path> result;
    std::error_code ec;
    for (fs::directory_iterator it(character / "voices", ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code error;
        if (fs::is_regular_file(it->path() / "voice.json", error)) result.push_back(it->path());
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        const bool first = a.filename() == "default", second = b.filename() == "default";
        return first != second ? first : a < b;
    });
    if (!id.empty()) {
        auto preferred = std::find_if(result.begin(), result.end(), [&](const auto& folder) {
            return Text(Metadata(folder / "voice.json"), "ID") == id;
        });
        if (preferred != result.end()) std::rotate(result.begin(), preferred, preferred + 1);
    }
    return result;
}
} // namespace nesora::styles
