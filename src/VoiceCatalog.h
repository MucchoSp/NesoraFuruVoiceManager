#pragma once

#include <filesystem>
#include <string>
#include <vector>

struct VoiceInfo
{
    std::string name;
    std::string version;
    std::string description;
};

struct VoiceCatalog
{
    std::vector<VoiceInfo> voices;
    std::size_t unreadable = 0;
};

// Reads voices/<folder>/voice.json. Directory access errors propagate to the caller.
VoiceCatalog ReadVoiceCatalog(const std::filesystem::path& root);
