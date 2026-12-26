#include "VoiceCatalog.h"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;

namespace {
std::string Text(const nlohmann::json& object, const char* key)
{
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

void AddVoice(VoiceCatalog& catalog, Character& character, const fs::path& folder, bool legacy)
{
    std::ifstream file(folder / "voice.json", std::ios::binary);
    const auto data = file ? nlohmann::json::parse(file, nullptr, false) : nlohmann::json{};
    if (!data.is_object()) {
        ++catalog.unreadable;
        return;
    }
    auto name = Text(data, "name");
    if (name.empty()) name = folder.filename().u8string();
    character.voices.push_back({folder, legacy ? "" : folder.filename().u8string(),
                                name, Text(data, "version"), Text(data, "description")});
}
}

VoiceCatalog ReadVoiceCatalog(const fs::path& root)
{
    VoiceCatalog catalog;
    for (const auto& entry : fs::directory_iterator(root / "voices")) {
        std::error_code ec;
        if (!entry.is_directory(ec)) {
            if (ec) ++catalog.unreadable;
            continue;
        }
        Character character;
        character.folder = entry.path();
        const auto before = catalog.unreadable;
        const auto styles = entry.path() / "voices";
        if (fs::is_directory(styles, ec)) {
            for (fs::directory_iterator it(styles, ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code error;
                if (it->is_directory(error))
                    AddVoice(catalog, character, it->path(), false);
                else if (error) ++catalog.unreadable;
            }
            if (ec) ++catalog.unreadable;
        }
        if (fs::is_regular_file(entry.path() / "voice.json", ec))
            AddVoice(catalog, character, entry.path(), true);

        if (character.voices.empty()) {
            if (before == catalog.unreadable) ++catalog.unreadable;
            continue;
        }
        std::sort(character.voices.begin(), character.voices.end(), [](const auto& a, const auto& b) {
            if ((a.style == "default") != (b.style == "default")) return a.style == "default";
            return a.style < b.style;
        });

        // A missing or incomplete profile should not hide otherwise usable voices.
        std::ifstream profile(entry.path() / "profile.json", std::ios::binary);
        if (profile) {
            auto data = nlohmann::json::parse(profile, nullptr, false);
            character.name = Text(data, "name");
            character.description = Text(data, "description");
        }
        if (character.name.empty())
            character.name = character.voices.front().style.empty() ?
                character.voices.front().name : entry.path().filename().u8string();
        catalog.characters.push_back(std::move(character));
    }
    std::sort(catalog.characters.begin(), catalog.characters.end(), [](const auto& a, const auto& b) {
        return a.name == b.name ? a.folder < b.folder : a.name < b.name;
    });
    return catalog;
}
