#include "VoiceCatalog.h"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;

VoiceCatalog ReadVoiceCatalog(const fs::path& root)
{
    VoiceCatalog catalog;
    for (const auto& entry : fs::directory_iterator(root / "voices"))
    {
        std::error_code error;
        if (!entry.is_directory(error))
        {
            if (error)
                ++catalog.unreadable;
            continue;
        }

        std::ifstream file(entry.path() / "voice.json", std::ios::binary);
        if (!file)
        {
            ++catalog.unreadable;
            continue;
        }
        try
        {
            const auto data = nlohmann::json::parse(file);
            auto name = data.value("name", std::string{});
            if (name.empty())
                name = entry.path().filename().u8string();
            catalog.voices.push_back({name, data.value("version", std::string{}),
                                       data.value("description", std::string{})});
        }
        catch (const nlohmann::json::exception&)
        {
            ++catalog.unreadable;
        }
    }
    std::stable_sort(catalog.voices.begin(), catalog.voices.end(),
                     [](const VoiceInfo& a, const VoiceInfo& b) { return a.name < b.name; });
    return catalog;
}
