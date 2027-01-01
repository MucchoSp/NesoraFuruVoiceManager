#pragma once
#include <NesoraDataLicense.h>

#include <filesystem>
#include <string>
#include <vector>

struct VoiceInfo {
    std::filesystem::path folder;
    std::string style; // Empty for a voice stored directly in the character folder.
    std::string name;
    std::string version;
    std::string description;
    std::string id;
    enum class Format { Legacy, V1, V2, Unsupported } format;
    bool duplicateId = false;
    std::string styleName, author;
    std::string sampleText, sampleAques;
    nesora::license::Info license;

    std::string Label() const {
        if (!styleName.empty()) return styleName;
        if (style.empty()) return "標準（直下）";
        return style == "default" ? "通常" : style;
    }
    bool CanBeDefault() const {
        return !duplicateId && !id.empty() && format != Format::Unsupported;
    }
};

struct Character {
    std::filesystem::path folder;
    std::string name;
    std::string description;
    std::vector<VoiceInfo> voices;
    std::string id, reading, defaultVoiceId;
    std::string author, version, age, parentName, copyright;
    std::filesystem::path icon, portrait;
    bool duplicateId = false;
    nesora::license::Info license;
};

struct VoiceCatalog {
    std::vector<Character> characters;
    std::vector<std::filesystem::path> unreadable;
};

VoiceCatalog ReadVoiceCatalog(const std::filesystem::path& root);
