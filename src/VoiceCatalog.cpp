#include "VoiceCatalog.h"

#include <algorithm>
#include <fstream>
#include <map>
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
    auto format = VoiceInfo::Format::Legacy;
    if (const auto it = data.find("formatVersion"); it != data.end())
        format = !it->is_number_integer() ? VoiceInfo::Format::Unsupported :
                 *it == 2 ? VoiceInfo::Format::V2 : *it == 1 ? VoiceInfo::Format::V1 : VoiceInfo::Format::Unsupported;
    character.voices.push_back({folder, legacy ? "" : folder.filename().u8string(),
                                name, Text(data, "version"), Text(data, "description"), Text(data, "ID"), format, false, Text(data, "styleName")});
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
            character.id = Text(data, "ID");
            character.reading = Text(data, "reading");
            character.defaultVoiceId = Text(data, "defaultVoiceId");
            if (!character.defaultVoiceId.empty()) {
                auto& voices = character.voices;
                const auto selected = std::find_if(voices.begin(), voices.end(), [&](const auto& item) {
                    return item.id == character.defaultVoiceId;
                });
                if (selected != voices.end()) std::rotate(voices.begin(), selected, selected + 1);
            }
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
    std::map<std::string, VoiceInfo*> first;
    std::map<std::string, Character*> profiles;
    for (auto& character : catalog.characters) {
        if (!character.id.empty()) {
            const auto [it, inserted] = profiles.emplace(character.id, &character);
            if (!inserted) character.duplicateId = it->second->duplicateId = true;
        }
        for (auto& voice : character.voices) {
            if (voice.id.empty()) continue;
            const auto [it, inserted] = first.emplace(voice.id, &voice);
            if (!inserted) voice.duplicateId = it->second->duplicateId = true;
        }
    }
    return catalog;
}
