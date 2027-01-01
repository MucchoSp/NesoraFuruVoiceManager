#include "CharacterStore.h"
#include "Templates.h"
#include <NesoraVoiceFormat.h>
#include <NesoraDirectoryLock.h>
#include <algorithm>
#include <fstream>
#include <regex>

namespace fs = std::filesystem;
namespace {
using Json = CharacterStore::Json;
constexpr auto busy = "ほかの画面で同じキャラクターを処理中です。少し待ってからもう一度操作してください。";

std::string Read(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("ファイルを読み込めません。");
    return std::string(std::istreambuf_iterator<char>(file), {});
}

void Write(const fs::path& path, const Json& data)
{
    std::ofstream file;
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file.open(path, std::ios::binary);
    file << data.dump(2) << '\n';
    file.close();
}

Json DerivedVoice(const fs::path& file, const VoiceInfo& source)
{
    auto voice = Json::parse(Read(file));
    nesora::NormalizeVoice(voice);
    if (voice.value("ID", "") != source.id || !voice.contains("formants") || !voice.contains("consonants"))
        throw std::runtime_error("複製元の声が変わったか、合成用のデータがありません。");
    voice.erase("parentVoiceId");
    if (!source.id.empty() && !source.duplicateId) voice["parentVoiceId"] = source.id;
    voice["parentVoiceName"] = source.name;
    if (!voice.contains("version")) voice["version"] = "1.0.0";
    return voice;
}

void CheckChild(const fs::path& child);

// Both character creation and adding a new style use the same embedded defaults.
void WriteStyle(const fs::path& directory, const Json& profile, const std::string& voiceId,
                const std::string& label, const VoiceInfo* source)
{
    auto rules = Json::parse(initialProsody);
    Json voice;
    if (source) {
        voice = DerivedVoice(source->folder / "voice.json", *source);
        const auto path = source->folder / "prosody.json";
        if (fs::exists(path)) {
            rules = Json::parse(Read(path));
            nesora::NormalizeProsody(rules);
            if (rules.at("type") != "rule") throw std::runtime_error("未対応の韻律形式です。");
        }
    } else {
        voice = Json::parse(initialVoice);
        const auto sourceId = voice.at("ID").get<std::string>();
        const auto sourceName = voice.at("name").get<std::string>();
        voice["parentVoiceId"] = sourceId;
        voice["parentVoiceName"] = sourceName;
        voice["name"] = profile.at("name");
        voice["author"] = profile.value("author", "");
        voice["version"] = "1.0.0";
        voice["description"] = "";
        voice["sampleText"] = {{"text", "こんにちは。"}, {"aques", "コンニチワ。"}};
    }
    voice["ID"] = voiceId;
    voice["styleName"] = label;
    fs::create_directories(directory);
    if (source) {
        const auto license = nesora::license::Read(voice);
        if (!license.file.empty()) {
            nesora::license::Validate(license);
            const auto file = source->folder / fs::u8path(license.file);
            if (fs::exists(file)) {
                CheckChild(file);
                fs::copy_file(file, directory / file.filename());
            }
        }
    }
    Write(directory / "voice.json", voice);
    Write(directory / "prosody.json", rules);
}

void CheckChild(const fs::path& child)
{
    if (fs::is_symlink(child) || fs::canonical(child) != fs::canonical(child.parent_path()) / child.filename())
        throw std::runtime_error("リンクを含むフォルダーは操作できません。");
}

// Never traverse an external link or share writable files with the original.
void CopyContents(const fs::path& from, const fs::path& to)
{
    for (const auto& item : fs::directory_iterator(from)) {
        const auto& path = item.path();
        CheckChild(path);
        const auto target = to / path.filename();
        if (item.is_directory()) {
            if (!fs::create_directory(target)) throw std::runtime_error("複製先がすでに存在します。");
            CopyContents(path, target);
        } else if (item.is_regular_file()) {
            fs::copy_file(path, target);
        } else {
            throw std::runtime_error("複製できないファイルがあります。");
        }
    }
}

const VoiceInfo& FindStyle(const Character& character, const VoiceInfo& selected)
{
    for (const auto& item : character.voices) {
        if (item.folder != selected.folder || item.id != selected.id || item.Label() != selected.Label()) continue;
        if (item.format == VoiceInfo::Format::Unsupported)
            throw std::runtime_error("未対応の声ファイル形式です。");
        CheckChild(item.folder);
        CheckChild(item.folder / "voice.json");
        if (fs::exists(item.folder / "prosody.json")) CheckChild(item.folder / "prosody.json");
        return item;
    }
    throw std::runtime_error("話し方が変更されました。一覧を再読み込みしてください。");
}

void CheckRelative(const std::string& value)
{
    auto path = fs::u8path(value);
    if (path.has_root_path() || value.find(':') != std::string::npos)
        throw std::runtime_error("画像はキャラクター内の相対パスで指定してください。");
    for (const auto& part : path)
        if (part == "..") throw std::runtime_error("画像に上位フォルダーは指定できません。");
}

void ApplyImages(Json& result, const std::map<std::string, fs::path>& images,
                 const fs::path& dest, const std::string& token, std::vector<fs::path>& copied)
{
    auto& resources = result.at("resources");
    for (const auto& [key, source] : images) {
        if (key != "icon" && key != "character") throw std::runtime_error("不明な画像です。");
        if (source.empty()) { resources.erase(key); continue; }
        auto dir = dest / "resources";
        fs::create_directories(dir);
        if (fs::canonical(dir).parent_path() != fs::canonical(dest))
            throw std::runtime_error("外部の画像フォルダーには保存できません。");
        auto relative = fs::path("resources") / (key + "-" + token + source.extension().u8string());
        fs::copy_file(source, dest / relative);
        copied.push_back(dest / relative);
        resources[key] = relative.generic_u8string();
    }
    for (auto* key : {"icon", "character"}) CheckRelative(resources.value(key, ""));
}
}

CharacterStore::CharacterStore(const Path& root, const Character* existing)
    : creating(!existing)
{
    if (creating) {
        id = nesora::NewVoiceId();
        folder = root / "voices" / id;
        initialVoiceId = nesora::NewVoiceId();
        profile = {{"defaultVoiceId", initialVoiceId}};
    } else {
        selection = *existing;
        folder = existing->folder;
        if (fs::canonical(folder).parent_path() != fs::canonical(root / "voices"))
            throw std::runtime_error("voices の外部にあるフォルダーは編集できません。");
        auto path = folder / "profile.json";
        hadProfile = fs::exists(path);
        if (hadProfile) {
            original = Read(path);
            profile = Json::parse(original, nullptr, false);
            if (!profile.is_object() || (profile.contains("formatVersion") &&
                (!profile.at("formatVersion").is_number_integer() || profile.at("formatVersion") != 1)))
                throw std::runtime_error("プロフィールが壊れているか、未対応の形式です。上書きはできません。");
        } else profile = Json::object();
        id = profile.value("ID", "");
        if (id.empty()) id = nesora::NewVoiceId();
        if (profile.value("name", "").empty()) profile["name"] = existing->name;
        auto migrate = [&](const char* oldKey, const char* key) {
            if (!profile.contains(oldKey)) return;
            if (!profile.contains(key)) profile[key] = profile.at(oldKey).get<std::string>();
            profile.erase(oldKey);
        };
        migrate("parent", "author");
        migrate("parent_Nesora", "parentCharacterName");
        migrate("parentNesora", "parentCharacterName");
    }
    profile["ID"] = id;
    profile["formatVersion"] = 1;
    if (!profile.contains("version")) profile["version"] = "1.0.0";
    for (auto* key : {"resources", "profile"}) {
        if (!profile.contains(key)) profile[key] = Json::object();
        if (!profile.at(key).is_object()) throw std::runtime_error("プロフィールの構造が不正です。");
    }
    auto& detail = profile.at("profile");
    if (!detail.contains("color")) detail["color"] = Json::object();
    if (!detail.at("color").is_object()) throw std::runtime_error("色の設定が不正です。");
}

CharacterStore::Path CharacterStore::Save() const
{
    if (creating) fs::create_directories(folder.parent_path());
    const nesora::DirectoryLock lock(creating ? folder.parent_path() : folder, busy);
    return SaveLocked(profile);
}

// RemoveStyle holds the same lock through the default change and any rollback.
CharacterStore::Path CharacterStore::SaveLocked(Json result) const
{
    nesora::license::CheckTypes(result);
    nesora::license::Validate(nesora::license::Read(result));
    if (result.value("name", "").empty()) throw std::runtime_error("キャラクター名を入力してください。");
    if (result.value("ID", "") != id || result.value("formatVersion", 0) != 1)
        throw std::runtime_error("ID または形式の変更はできません。");
    if (result.value("parentCharacterId", "") == id)
        throw std::runtime_error("自分自身は派生元にできません。");
    const auto& color = result.at("profile").at("color");
    for (auto* key : {"primary", "secondary", "accent"}) {
        if (color.contains(key) && !std::regex_match(color.at(key).get<std::string>(), std::regex("#[0-9a-fA-F]{6}")))
            throw std::runtime_error("色は #A40440 のように指定してください。");
    }
    const auto selected = result.value("defaultVoiceId", "");
    if (creating) {
        if (selected != initialVoiceId) throw std::runtime_error("初期の声の ID が不正です。");
    } else CheckProfile();
    const auto token = nesora::NewVoiceId();
    const auto dest = creating ? folder.parent_path() / (".new-" + token) : folder;
    const auto temp = dest / ("profile-" + token + ".tmp");
    const auto target = dest / "profile.json";
    std::vector<Path> copied;
    if (creating && !fs::create_directory(dest)) throw std::runtime_error("作業フォルダーを作成できません。");
    try {
        if (creating) {
            WriteStyle(dest / "voices/default", result, initialVoiceId, "通常", nullptr);
        }
        ApplyImages(result, images, dest, token, copied);
        Write(temp, result);
        if (!creating) {
            const auto current = CurrentCharacter();
            if (!selected.empty() && std::none_of(current.voices.begin(), current.voices.end(),
                    [&](const auto& voice) { return voice.id == selected && voice.CanBeDefault(); }))
                throw std::runtime_error("既定の話し方を確認できません。一覧を再読み込みしてください。");
            CheckProfile();
        }
        fs::rename(temp, target);
        if (creating) fs::rename(dest, folder);
    } catch (...) {
        std::error_code ec;
        if (creating) fs::remove_all(dest, ec);
        else {
            fs::remove(temp, ec);
            for (const auto& path : copied) fs::remove(path, ec);
        }
        throw;
    }
    return folder;
}

void CharacterStore::CheckProfile() const
{
    if (creating) throw std::runtime_error("先にキャラクターを保存してください。");
    CheckChild(folder.parent_path());
    CheckChild(folder);
    if (fs::exists(folder / "voices")) CheckChild(folder / "voices");
    const auto config = folder / "profile.json";
    if (fs::exists(config)) CheckChild(config);
    if (hadProfile != fs::exists(config) || (hadProfile && Read(config) != original))
        throw ProfileConflict();
}

Character CharacterStore::CurrentCharacter() const
{
    CheckProfile();
    auto catalog = ReadVoiceCatalog(folder.parent_path().parent_path());
    for (auto& character : catalog.characters) {
        if (character.folder != folder) continue;
        if (character.id != selection.id)
            throw std::runtime_error("キャラクターの ID が変わりました。一覧を再読み込みしてください。");
        return std::move(character);
    }
    throw std::runtime_error("キャラクターが見つかりません。一覧を再読み込みしてください。");
}

Character CharacterStore::CheckedSelection() const
{
    auto current = CurrentCharacter();
    const auto sameVoice = [](const VoiceInfo& a, const VoiceInfo& b) {
        return a.folder == b.folder && a.id == b.id && a.format == b.format && a.Label() == b.Label();
    };
    if (current.id != selection.id || current.name != selection.name ||
        current.defaultVoiceId != selection.defaultVoiceId ||
        !std::equal(current.voices.begin(), current.voices.end(),
                    selection.voices.begin(), selection.voices.end(), sameVoice))
        throw std::runtime_error("対象のキャラクターまたは話し方が変わりました。一覧を再読み込みしてください。");
    return current;
}

CharacterStore::Path CharacterStore::DuplicateCharacter(const std::string& name) const
{
    const nesora::DirectoryLock lock(folder, busy);
    const auto character = CheckedSelection();
    if (name.find_first_not_of(" \t\r\n") == std::string::npos)
        throw std::runtime_error("新しいキャラクターの名前を入力してください。");
    const auto root = folder.parent_path().parent_path();
    for (const auto& other : ReadVoiceCatalog(root).characters)
        if (name == other.name) throw std::runtime_error("同じ名前のキャラクターがいます。別の名前を入力してください。");
    for (auto key : {"icon", "character"}) CheckRelative(profile.at("resources").value(key, ""));
    const auto newId = nesora::NewVoiceId();
    auto result = profile;
    result["ID"] = newId;
    result["name"] = name;
    result.erase("parentCharacterId");
    if (!character.id.empty() && !character.duplicateId) result["parentCharacterId"] = character.id;
    result["parentCharacterName"] = character.name;

    // Publish the package only after every style and the profile have independent IDs.
    const auto destination = folder.parent_path() / newId;
    const auto temp = root / (".copy-" + newId);
    if (fs::exists(destination) || !fs::create_directory(temp))
        throw std::runtime_error("複製先を作成できません。");
    try {
        CopyContents(folder, temp);
        size_t count = fs::exists(temp / "voice.json") ? 1 : 0;
        if (fs::exists(temp / "voices"))
            for (const auto& item : fs::directory_iterator(temp / "voices"))
                if (item.is_directory() && fs::exists(item.path() / "voice.json")) ++count;
        if (count != character.voices.size())
            throw std::runtime_error("読み込めない話し方があります。声ファイルを確認してください。");

        // An edited profile can select a different default than the on-disk profile.
        const auto selected = profile.value("defaultVoiceId", "");
        for (const auto& source : character.voices) {
            const auto dir = source.style.empty() ? temp : temp / "voices" / source.folder.filename();
            const auto file = dir / "voice.json";
            auto voice = DerivedVoice(file, source);
            const auto voiceId = nesora::NewVoiceId();
            voice["ID"] = voiceId;
            if (voice.value("name", "").empty() || source.name == character.name) voice["name"] = name;
            if (source.styleName.empty()) voice["styleName"] = source.Label();
            if (source.folder == character.voices.front().folder ||
                (!selected.empty() && selected == source.id && source.CanBeDefault()))
                result["defaultVoiceId"] = voiceId;
            Write(file, voice);
        }
        std::vector<Path> copied;
        ApplyImages(result, images, temp, newId, copied);
        Write(temp / "profile.json", result);
        CheckedSelection();
        fs::rename(temp, destination);
    } catch (...) {
        std::error_code ec;
        fs::remove_all(temp, ec);
        throw;
    }
    return destination;
}

CharacterStore::Path CharacterStore::RemoveCharacter() const
{
    const nesora::DirectoryLock lock(folder, busy);
    const auto character = CheckedSelection();
    const auto root = folder.parent_path().parent_path();
    const auto trash = root / ".deleted-characters";
    fs::create_directories(trash);
    CheckChild(trash);
    const auto entry = trash / nesora::NewVoiceId();
    if (!fs::create_directory(entry)) throw std::runtime_error("退避先を作成できません。");
    const auto backup = entry / "files";
    try {
        Write(entry / "restore.json", {
            {"character", character.name}, {"characterId", character.id},
            {"originalFolder", folder.lexically_relative(root).generic_u8string()}
        });
        // A single rename keeps the profile, voices, assets and custom files together.
        CheckedSelection();
        fs::rename(folder, backup);
    } catch (...) {
        std::error_code ec;
        fs::remove(entry / "restore.json", ec);
        fs::remove(entry, ec);
        throw;
    }
    return backup;
}

CharacterStore::Path CharacterStore::AddStyle(const std::string& label, const VoiceInfo* source) const
{
    const nesora::DirectoryLock lock(folder, busy);
    if (label.find_first_not_of(" \t\r\n") == std::string::npos)
        throw std::runtime_error("話し方の名前を入力してください。");
    const auto validate = [&](const Character& character) {
        for (const auto& voice : character.voices)
            if (voice.Label() == label) throw std::runtime_error("同じ名前の話し方があります。別の名前を入力してください。");
        return source ? &FindStyle(character, *source) : nullptr;
    };
    const auto character = CurrentCharacter();
    const auto* originalVoice = validate(character);
    const auto voiceId = nesora::NewVoiceId();
    // Keep unfinished files outside the catalog. Never use display text as a path.
    const auto temp = folder / (".new-" + voiceId);
    const auto destination = folder / "voices" / voiceId;
    fs::create_directories(destination.parent_path());
    CheckChild(destination.parent_path());
    if (fs::exists(destination) || !fs::create_directory(temp))
        throw std::runtime_error("新しい話し方のフォルダーを作成できません。");
    try {
        WriteStyle(temp, profile, voiceId, label, originalVoice);
        validate(CurrentCharacter());
        fs::rename(temp, destination);
    } catch (...) {
        std::error_code ec;
        fs::remove_all(temp, ec);
        throw;
    }
    return destination;
}

CharacterStore::Path CharacterStore::RemoveStyle(const VoiceInfo& selected, const std::string& replacementId)
{
    const nesora::DirectoryLock lock(folder, busy);
    const auto character = CurrentCharacter();
    const auto& voice = FindStyle(character, selected);
    const bool changeDefault = !voice.id.empty() && voice.id == character.defaultVoiceId;
    if (!changeDefault && !replacementId.empty())
        throw std::runtime_error("既定の話し方が変わりました。一覧を再読み込みしてください。");
    const auto validateRemoval = [&](const Character& current) {
        if (current.defaultVoiceId != character.defaultVoiceId) throw ProfileConflict();
        if (current.voices.size() <= 1)
            throw std::runtime_error("最後の話し方は削除できません。先に別の話し方を作成してください。");
        const auto& nextDefault = changeDefault ? replacementId : current.defaultVoiceId;
        if (!changeDefault && nextDefault.empty()) return;
        const auto valid = [&](const VoiceInfo& other) {
            return other.folder != voice.folder && other.CanBeDefault() && other.id == nextDefault;
        };
        if (std::none_of(current.voices.begin(), current.voices.end(), valid))
            throw std::runtime_error("削除後の既定の話し方を確認できません。一覧を再読み込みしてください。");
    };
    validateRemoval(character);

    // Reversible removal. A legacy voice shares its folder with profile.json and other styles.
    const auto trash = folder.parent_path().parent_path() / ".deleted-styles";
    fs::create_directories(trash);
    CheckChild(trash);
    const auto entry = trash / nesora::NewVoiceId();
    if (!fs::create_directory(entry)) throw std::runtime_error("退避先を作成できません。");
    const auto backup = entry / "files";
    const auto prosody = folder / "prosody.json";
    bool movedVoice = false, movedProsody = false;
    try {
        Write(entry / "restore.json", {
            {"character", character.name}, {"characterId", character.id}, {"styleName", voice.Label()},
            {"voiceId", voice.id}, {"wasDefault", changeDefault},
            {"originalFolder", voice.folder.lexically_relative(trash.parent_path()).generic_u8string()}
        });
        const auto latest = CurrentCharacter();
        FindStyle(latest, selected);
        validateRemoval(latest);
        if (voice.style.empty()) {
            fs::create_directory(backup);
            if (fs::exists(prosody)) {
                fs::rename(prosody, backup / "prosody.json");
                movedProsody = true;
            }
            fs::rename(folder / "voice.json", backup / "voice.json");
        } else {
            fs::rename(voice.folder, backup);
        }
        movedVoice = true;
        if (changeDefault) {
            auto updated = profile;
            updated["defaultVoiceId"] = replacementId;
            SaveLocked(updated);
            profile.swap(updated);
        }
    } catch (...) {
        if (movedVoice) {
            if (voice.style.empty()) fs::rename(backup / "voice.json", folder / "voice.json");
            else fs::rename(backup, voice.folder);
        }
        if (movedProsody) fs::rename(backup / "prosody.json", prosody);
        std::error_code ec;
        if (voice.style.empty()) fs::remove(backup, ec);
        fs::remove(entry / "restore.json", ec);
        fs::remove(entry, ec);
        throw;
    }
    return backup;
}
