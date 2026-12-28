#include "CharacterStore.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

static void Expect(bool test, const char* message)
{
    if (!test) throw std::runtime_error(message);
}

static void Write(const fs::path& file, const std::string& contents)
{
    fs::create_directories(file.parent_path());
    std::ofstream stream(file);
    stream << contents;
    Expect(stream.good(), "fixture write");
}

int main()
{
    // Leave room for the two generated IDs and image filenames under long Windows temp paths.
    const auto root = fs::temp_directory_path() /
        ("NC-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 1;
    int status = 0;
    try {
        const auto character = root / "voices" / fs::u8path("キャラクター A");
        const auto styles = character / "voices";
        Write(character / "resources/icon.png", "icon");
        Write(character / "resources/portrait.jpg", "portrait");
        Write(character / "profile.json", R"({"name":"A","description":"profile","author":"作者","version":"v2",
            "profile":{"age":19},"resources":{"icon":"resources/icon.png","character":"resources/portrait.jpg"}})");
        Write(styles / "default/voice.json", R"({"name":"same name","version":"v1","author":"声の作者",
            "sampleText":{"text":"こんにちは。","aques":"ア'メ。"},"formatVersion":1,"ID":"same"})");
        const auto soft = styles / fs::u8path("01 小声");
        Write(soft / "voice.json", R"({"name":"same name","description":"soft","ID":"same"})");
        Write(styles / "bad/voice.json", "{");
        Write(character / "resources/voice.json", "{}");
        Write(root / "voices/old/profile.json",
              R"({"resources":{"icon":"../キャラクター A/resources/icon.png","character":"missing.png"}})");
        Write(root / "voices/old/voice.json", R"({"name":"B","formatVersion":3})");
        Write(root / "voices/C/profile.json", "null");
        Write(root / "voices/C/voices/default/voice.json", "{}");
        auto catalog = ReadVoiceCatalog(root);
        Expect(catalog.characters.size() == 3 && catalog.unreadable == 1, "invalid voice isolation");
        auto& first = catalog.characters.at(0);
        Expect(first.name == "A" && first.description == "profile", "character metadata");
        Expect(first.voices.size() == 2 && first.voices.at(0).style == "default", "default first");
        Expect(first.author == "作者" && first.version == "v2" && first.age == "19" &&
               first.voices.at(0).author == "声の作者", "profile and voice authors");
        Expect(fs::equivalent(first.icon, character / "resources/icon.png") &&
               fs::equivalent(first.portrait, character / "resources/portrait.jpg"), "character artwork");
        Expect(catalog.characters.at(1).icon.empty() && catalog.characters.at(1).portrait.empty(),
               "ignore external and missing pictures without hiding the voice");
        Expect(first.voices.at(0).sampleText == "こんにちは。" && first.voices.at(0).sampleAques == "ア'メ。" &&
               first.voices.at(1).sampleText.empty(), "optional preview text");
        Expect(first.voices.at(0).version == "v1" && first.voices.at(1).description == "soft", "voice metadata");
        Expect(first.voices[0].format == VoiceInfo::Format::V1 && first.voices[1].format == VoiceInfo::Format::Legacy, "formats");
        Expect(first.voices[0].duplicateId && first.voices[1].duplicateId, "both duplicates");
        Expect(catalog.characters.at(1).voices.front().format == VoiceInfo::Format::Unsupported, "future format");
        Expect(!catalog.characters.at(2).voices.front().duplicateId, "missing IDs");
        Expect(first.voices.at(1).folder == soft, "same voice names must keep different paths");
        Expect(catalog.characters.at(1).voices.front().folder == root / "voices/old", "legacy path");
        Expect(catalog.characters.at(2).name == "C", "profile fallback");
        auto isolated = root / "isolated";
        CharacterStore fresh(isolated, nullptr);
        fresh.profile["name"] = "新規";
        fresh.profile["reading"] = "しんき";
        fresh.profile["extension"] = {{"extra", true}};
        Write(root / "icon.png", "asset");
        fresh.images["icon"] = root / "icon.png";
        auto saved = fresh.Save();
        auto updated = ReadVoiceCatalog(isolated);
        const auto& created = updated.characters.at(0);
        Expect(created.id.size() == 32 && created.reading == "しんき", "new profile");
        Expect(created.voices.at(0).id != created.id && created.voices.at(0).id == created.defaultVoiceId, "new IDs");
        Expect(created.voices.at(0).format == VoiceInfo::Format::V2 && created.voices.at(0).styleName == "通常", "initial style");
        auto parse = [](const fs::path& path) { return nlohmann::json::parse(std::ifstream(path)); };
        auto rules = parse(saved / "voices/default/prosody.json");
        Expect(rules.at("formatVersion") == 1 && rules.contains("duration") && rules.contains("pitch"), "rules");
        const auto initial = parse(saved / "voices/default/voice.json");
        Expect(initial.at("parentVoiceId") != created.defaultVoiceId && initial.at("name") == "新規", "template");
        auto config = saved / "profile.json";
        const auto image = saved / parse(config).at("resources").at("icon").get<std::string>();
        Expect(fs::exists(image), "image copy");
        Write(saved / "voices/alt/voice.json", R"({"formatVersion":2,"ID":"other","styleName":"小声"})");
        CharacterStore edit(isolated, &created), stale(isolated, &created);
        edit.profile["name"] = "編集";
        edit.profile["defaultVoiceId"] = "other";
        edit.images["icon"].clear();
        edit.Save();
        auto edited = ReadVoiceCatalog(isolated).characters.at(0);
        Expect(edited.name == "編集" && edited.id == created.id && edited.voices.front().styleName == "小声", "edit");
        Expect(parse(config).at("extension").at("extra") && !parse(config).at("resources").contains("icon") &&
               fs::exists(image), "extensions and assets");
        Expect(parse(saved / "voices/default/voice.json") == initial, "profile edit leaves voice intact");
        auto rejected = [](auto operation) {
            try { operation(); } catch (const std::exception&) { return true; }
            return false;
        };
        Expect(rejected([&] { stale.Save(); }) && parse(config).at("name") == "編集", "concurrent edit");
        Write(config, R"({"formatVersion":2})");
        Expect(rejected([&] { CharacterStore unsupported(isolated, &edited); }), "future profile");
        Write(config, R"({"parent":"作者","parent_Nesora":"派生元"})");
        CharacterStore legacy(isolated, &edited);
        Expect(legacy.profile.at("author") == "作者" && legacy.profile.at("parentCharacterName") == "派生元", "legacy");

        const auto work = root / "style-tests";
        CharacterStore setup(work, nullptr);
        setup.profile["name"] = "話し方テスト";
        setup.profile["author"] = "作者";
        const auto package = setup.Save();
        auto current = [&]() { return ReadVoiceCatalog(work).characters.at(0); };
        auto owner = current();
        CharacterStore stylesStore(work, &owner);
        const auto base = owner.voices.front();
        Expect(rejected([&] { stylesStore.RemoveStyle(base, ""); }), "protect last style");
        Expect(rejected([&] { stylesStore.AddStyle("通常"); }) && rejected([&] { stylesStore.AddStyle(" "); }), "style label");
        auto customized = parse(base.folder / "voice.json");
        customized["f0"] = 188.0;
        customized["version"] = "春の試作";
        customized["extension"] = 42;
        Write(base.folder / "voice.json", customized.dump());
        Write(base.folder / "prosody.json", R"({"type":"rule","version":1,"pitch":{"baseHz":222}})");
        const auto blank = stylesStore.AddStyle("やさしい");
        const auto copy = stylesStore.AddStyle("通常のコピー", &base);
        const auto createdStyle = parse(blank / "voice.json");
        const auto copied = parse(copy / "voice.json");
        Expect(createdStyle.at("author") == "作者" && createdStyle.at("name") == "話し方テスト" &&
               createdStyle.at("styleName") == "やさしい" && createdStyle.at("f0") != 188 &&
               parse(blank / "prosody.json") == rules, "new style");
        Expect(copied.at("ID") != createdStyle.at("ID") && copied.at("ID") != base.id &&
               copied.at("parentVoiceId") == base.id && copied.at("version") == "春の試作" &&
               copied.at("extension") == 42 && copied.at("f0") == 188, "copy voice");
        Expect(parse(copy / "prosody.json").at("pitch").at("baseHz") == 222 &&
               parse(copy / "prosody.json").at("formatVersion") == 1 &&
               parse(base.folder / "prosody.json").contains("version"), "copy rules, preserve original");
        Expect(current().voices.size() == 3 && current().defaultVoiceId == base.id, "keep default");
        Expect(rejected([&] { stylesStore.RemoveStyle(base, base.id); }) && fs::exists(base.folder), "invalid replacement");
        const auto archived = stylesStore.RemoveStyle(base, copied.at("ID").get<std::string>());
        const auto restore = parse(archived.parent_path() / "restore.json");
        Expect(restore.at("wasDefault") && restore.at("voiceId") == base.id &&
               restore.at("originalFolder") == base.folder.lexically_relative(work).generic_u8string(), "restore details");
        Expect(parse(archived / "voice.json") == customized && !fs::exists(base.folder) &&
               current().voices.front().folder == copy && current().defaultVoiceId == copied.at("ID"), "replace default");
        auto after = current();
        CharacterStore updatedStore(work, &after);
        const auto archived2 = updatedStore.RemoveStyle(after.voices.back(), "");
        Expect(parse(archived2 / "voice.json") == createdStyle && current().voices.size() == 1, "delete secondary");
        Expect(rejected([&] { updatedStore.RemoveStyle(after.voices.back(), ""); }), "stale selection");
        Write(package / "voice.json", customized.dump());
        const auto mixed = current();
        const auto direct = mixed.voices.back();
        Expect(direct.style.empty(), "found legacy voice");
        const auto fromLegacy = updatedStore.AddStyle("旧形式の複製", &direct);
        Expect(parse(fromLegacy / "prosody.json") == rules, "missing prosody fallback");
        const auto archived3 = updatedStore.RemoveStyle(direct, "");
        Expect(parse(archived3 / "voice.json") == customized && fs::exists(package / "profile.json") &&
               fs::exists(copy / "voice.json") && !fs::exists(package / "voice.json"), "remove legacy safely");
        Write(copy / "prosody.json", R"({"formatVersion":99})");
        Expect(rejected([&] { updatedStore.AddStyle("未対応", &after.voices.front()); }) &&
               current().voices.size() == 2, "no half-created style");
        Write(package / "profile.json", "{}");
        Expect(rejected([&] { updatedStore.RemoveStyle(after.voices.front(), ""); }) &&
               fs::exists(copy / "voice.json"), "concurrent profile change");

        // Duplicate a package with a non-default folder selected, a custom voice name,
        // an image and some unrelated files. Nothing in the new package is shared.
        const auto home = root / "c";
        CharacterStore seed(home, nullptr);
        seed.profile["name"] = "元キャラ";
        seed.profile["version"] = "夏版";
        seed.profile["reading"] = "もときゃら";
        seed.profile["extension"] = 17;
        seed.profile["resources"]["icon"] = "resources/a.png";
        auto src = seed.Save();
        Write(src / "resources/a.png", "original");
        Write(src / "LICENSE", "license");
        auto alt = parse(src / "voices/default/voice.json");
        alt["name"] = "独自の声名";
        alt["styleName"] = "小声";
        alt["ID"] = "alternate";
        alt["version"] = "声の版";
        Write(src / "voices/alt/voice.json", alt.dump());
        Write(src / "voices/alt/prosody.json", R"({"formatVersion":1,"pitch":{"baseHz":244}})");
        auto originalProfile = parse(src / "profile.json");
        originalProfile["defaultVoiceId"] = "alternate";
        Write(src / "profile.json", originalProfile.dump());
        auto originalCharacter = ReadVoiceCatalog(home).characters.front();
        CharacterStore from(home, &originalCharacter);
        Expect(rejected([&] { from.DuplicateCharacter("元キャラ"); }) &&
               rejected([&] { from.DuplicateCharacter("  "); }), "invalid character names");
        const auto clone = from.DuplicateCharacter("コピー");
        const auto cloneProfile = parse(clone / "profile.json");
        const auto clonedDefault = parse(clone / "voices/default/voice.json");
        const auto clonedAlt = parse(clone / "voices/alt/voice.json");
        Expect(cloneProfile.at("ID") != originalCharacter.id && cloneProfile.at("name") == "コピー" &&
               cloneProfile.at("parentCharacterId") == originalCharacter.id && cloneProfile.at("extension") == 17 &&
               cloneProfile.at("version") == "夏版" && cloneProfile.at("reading") == "もときゃら", "clone profile");
        Expect(clonedDefault.at("name") == "コピー" && clonedAlt.at("name") == "独自の声名" &&
               clonedAlt.at("version") == "声の版" && clonedAlt.at("styleName") == "小声" &&
               clonedAlt.at("parentVoiceId") == "alternate" && clonedAlt.at("ID") == cloneProfile.at("defaultVoiceId") &&
               parse(clone / "voices/alt/prosody.json") == parse(src / "voices/alt/prosody.json"), "clone styles");
        auto both = ReadVoiceCatalog(home);
        Expect(both.characters.size() == 2 && both.unreadable == 0, "complete clone only");
        for (const auto& item : both.characters)
            for (const auto& voice : item.voices)
                Expect(!voice.duplicateId && voice.id.size() && item.voices.front().style == "alt", "unique IDs and default");
        Expect(fs::exists(clone / "LICENSE") && fs::exists(clone / "resources/a.png"), "copy assets");
        Write(clone / "resources/a.png", "changed");
        Expect(!fs::equivalent(src / "resources/a.png", clone / "resources/a.png") &&
               parse(src / "profile.json") == originalProfile && parse(src / "voices/alt/voice.json") == alt, "source intact");
        const auto& cloneItem = both.characters.at(both.characters.front().folder == clone ? 0 : 1);
        CharacterStore clonedStore(home, &cloneItem);
        const auto removed = clonedStore.RemoveCharacter();
        Expect(!fs::exists(clone) && parse(removed / "profile.json") == cloneProfile &&
               fs::exists(removed / "resources/a.png") && parse(removed / "voices/alt/voice.json") == clonedAlt &&
               parse(removed.parent_path() / "restore.json").at("originalFolder") ==
                   clone.lexically_relative(home).generic_u8string(), "whole character archive");
        Expect(ReadVoiceCatalog(home).characters.size() == 1 && fs::exists(src), "only selected character removed");
        Write(src / "voices/alt/voice.json", "{");
        Expect(rejected([&] { from.RemoveCharacter(); }) && fs::exists(src), "stale deletion");
        auto partial = ReadVoiceCatalog(home).characters.front();
        CharacterStore broken(home, &partial);
        Expect(rejected([&] { broken.DuplicateCharacter("不完全"); }) &&
               ReadVoiceCatalog(home).characters.size() == 1, "no partial duplicate");
        for (const auto& item : fs::directory_iterator(home))
            Expect(item.path().filename().u8string().find(".copy-") != 0, "copy cleanup");
        Write(src / "voices/alt/voice.json", alt.dump());
        CharacterStore draft(home, &originalCharacter);
        draft.profile["author"] = "編集中";
        draft.profile["defaultVoiceId"] = parse(src / "voices/default/voice.json").at("ID");
        draft.images["icon"] = root / "icon.png";
        const auto separate = draft.DuplicateCharacter("別名保存");
        const auto separateProfile = parse(separate / "profile.json");
        Expect(separateProfile.at("author") == "編集中" &&
               separateProfile.at("defaultVoiceId") == parse(separate / "voices/default/voice.json").at("ID") &&
               fs::exists(separate / fs::u8path(separateProfile.at("resources").at("icon").get<std::string>())) &&
               parse(src / "profile.json") == originalProfile, "save copy retains edits and leaves original intact");
        for (const auto& item : ReadVoiceCatalog(home).characters)
            if (item.folder == separate) CharacterStore(home, &item).RemoveCharacter();
        const auto last = from.RemoveCharacter();
        Expect(ReadVoiceCatalog(home).characters.empty() && fs::exists(last / "LICENSE"), "archive last character");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        status = 1;
    }
    fs::remove_all(root);
    return status;
}
