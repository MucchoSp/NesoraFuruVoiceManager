#pragma once
#include "VoiceCatalog.h"
#include <map>
#include <stdexcept>
#include <nlohmann/json.hpp>

class CharacterStore {
public:
    using Json = nlohmann::json;
    using Path = std::filesystem::path;
    CharacterStore(const Path& root, const Character* existing);
    Json profile;
    std::map<std::string, Path> images;
    struct ProfileConflict : std::runtime_error {
        ProfileConflict() : std::runtime_error("編集中にプロフィールが変更されました。一覧を再読み込みしてください。") {}
    };
    Path Save() const;
    Path DuplicateCharacter(const std::string& name) const;
    Path RemoveCharacter() const;
    Path AddStyle(const std::string& label, const VoiceInfo* source = nullptr) const;
    Path RemoveStyle(const VoiceInfo& selected, const std::string& replacementId);
private:
    Path SaveLocked(Json result) const;
    void CheckProfile() const;
    Character CurrentCharacter() const;
    Character CheckedSelection() const;
    Character selection;
    Path folder;
    bool creating, hadProfile = false;
    std::string original, id, initialVoiceId;
};
