#pragma once

#include <filesystem>
#include <string>
#include <vector>

struct VoiceInfo {
    std::filesystem::path folder;
    std::string style; // Empty for a voice stored directly in the character folder.
    std::string name;
    std::string version;
    std::string description;
};

struct Character {
    std::filesystem::path folder;
    std::string name;
    std::string description;
    std::vector<VoiceInfo> voices;
};

struct VoiceCatalog {
    std::vector<Character> characters;
    std::size_t unreadable = 0;
};

VoiceCatalog ReadVoiceCatalog(const std::filesystem::path& root);
