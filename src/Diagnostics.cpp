// SPDX-License-Identifier: MIT
#define NOMINMAX
#include "Diagnostics.h"
#include "Packages.h"
#include "VoiceCatalog.h"
#include "Templates.h"
#include <NesoraEngineSelection.h>
#include <windows.h>

namespace diagnostics {
namespace {
namespace fs = std::filesystem;
namespace maker = nesora::maker;
using Json = nlohmann::json;

void Packages(Report& report, const Path& root)
{
    packages::EngineDefaults defaults;
    const auto items = packages::Scan(root, &defaults);
    Result engine{"音諳本体", "", ""};
    const auto selected = defaults.selected.empty() || !defaults.warning.empty()
        ? defaults.automatic : defaults.selected;
    if (selected.empty()) {
        engine.summary = "試聴に対応する本体がありません";
        engine.state = State::Warning;
    } else {
        engine.summary = (selected == defaults.selected ? "既定版 " : "自動選択 ") + selected;
    }
    if (!defaults.warning.empty()) {
        engine.details = defaults.warning + "\n";
        engine.state = State::Warning;
    }
    for (const auto& item : items) {
        if (!item.engine) continue;
        if (!item.version.empty() && !item.filesChecked) engine.state = State::Warning;
        engine.details += item.version + "　" + item.status + "\n" + item.details + "\n";
    }
    engine.details += engine.state == State::Warning ?
        "\n「本体」タブで対応版の導入・修復と既定版の設定を確認してください。" :
        "\n声に推奨版がある場合は、その版を優先します。";
    report.push_back(std::move(engine));

    for (const auto& item : items) {
        if (item.engine) continue;
        const bool dictionary = item.slot == "dictionary/open_jtalk_dic_utf_8-1.11";
        if (!dictionary && item.slot.rfind("dictionary/", 0) == 0) continue;
        const bool optional = item.slot == "voice-maker" || item.slot == "prosody-maker";
        Result row{item.name, item.status, item.details};
        if (optional && item.status == "未導入") {
            row.state = State::Info;
            row.summary = "未導入（任意）";
            row.details += "\n\nマネージャーからの試聴に制作器は不要です。";
        } else if (!item.filesChecked) {
            row.state = State::Warning;
            if (item.status == "未管理") row.summary = "ファイルを確認できません";
            row.details += "\n\n「アプリケーション」タブで導入状況を確認し、必要に応じて導入・修復してください。";
        } else {
            if (!item.version.empty()) row.summary += "　" + item.version;
            if (!item.managed) {
                row.state = State::Info;
                row.summary = "ファイルあり（未管理）";
            }
        }
        report.push_back(std::move(row));
    }
}

Json Read(const Path& file)
{
    std::ifstream stream(file, std::ios::binary);
    if (!stream) throw std::runtime_error("読み取れません。");
    auto data = Json::parse(stream, nullptr, false);
    if (!data.is_object()) throw std::runtime_error("JSON の形式が不正です。");
    return data;
}

void CheckVoice(const maker::Version& newest, const VoiceInfo& info)
{
    if (info.duplicateId) throw std::runtime_error("声の ID が重複しています。");
    auto data = Read(info.folder / "voice.json");
    nesora::NormalizeVoice(data);
    if (info.format == VoiceInfo::Format::V2 && info.id.find_first_not_of(" \t\r\n") == std::string::npos)
        throw std::runtime_error("声の ID がありません。声制作器で確認してください。");
    for (auto key : {"name", "version"})
        if (!data.contains(key) || !data.at(key).is_string())
            throw std::runtime_error(std::string(key) + " に文字列が必要です。");
    if (!data.contains("f0") || !data.at("f0").is_number() || data.at("f0") <= 0 ||
        !data.contains("fricative") || !data.at("fricative").is_number() ||
        !data.contains("consonants") || !data.at("consonants").is_object() ||
        !data.contains("formants") || !data.at("formants").is_object())
        throw std::runtime_error("f0・fricative・consonants・formants を確認してください。");
    if (data.contains("intonationScale") &&
        (!data.at("intonationScale").is_number() || data.at("intonationScale") < 0))
        throw std::runtime_error("intonationScale は 0 以上の数値にしてください。");
    if (data.contains("matchVoiceF0") && !data.at("matchVoiceF0").is_boolean())
        throw std::runtime_error("matchVoiceF0 は true または false にしてください。");
    for (auto key : {"u", "i", "A", "a", "m", "n"}) {
        const auto& banks = data.at("formants");
        if (!banks.contains(key) || !banks.at(key).is_array())
            throw std::runtime_error(std::string("formants.") + key + " に配列が必要です。");
        for (const auto& point : banks.at(key))
            for (auto field : {"frequency", "intensity", "width"})
                if (!point.contains(field) || !point.at(field).is_number())
                    throw std::runtime_error(std::string("formants.") + key + " の " + field + " が不正です。");
    }
    if (data.contains("engine")) {
        const auto& engine = data.at("engine");
        if (!engine.is_object()) throw std::runtime_error("engine の形式が不正です。");
        for (auto key : {"recommendedVersion", "minimumVersion"}) {
            if (!engine.contains(key)) continue;
            maker::Version version{};
            if (!engine.at(key).is_string() || (engine.at(key) != "" &&
                !maker::ParseVersion(engine.at(key).get<std::string>(), version)))
                throw std::runtime_error(std::string("engine.") + key + " の版が不正です。");
            if (std::string(key) == "minimumVersion" && newest != maker::Version{} && version > newest)
                throw std::runtime_error("この声に必要な本体 " + engine.at(key).get<std::string>() +
                                         " 以上を導入してください。");
        }
    }
}

// Rule format 1 accepts partial settings. Match the engine's numeric limits
// without loading a DLL or requiring the prosody maker to be installed.
bool RuleValue(const std::string& name, double value)
{
    auto between = [value](double low, double high) { return value >= low && value <= high; };
    if (name == "duration.silenceMs" || name == "duration.pauseMs") return between(5, 10000);
    if (name == "duration.referenceMs") return between(0, 1000);
    if (name == "duration.compensation") return between(0, 1);
    if (name == "duration.unvoicedScale" || name == "duration.phraseEndScale" ||
        name == "duration.utteranceEndScale") return between(0.01, 4);
    if (name.rfind("duration.", 0) == 0) return between(5, 1000);
    if (name == "pitch.baseHz") return between(20, 2000);
    if (name == "pitch.highSt" || name == "pitch.lowSt" || name == "pitch.questionSt" ||
        name == "pitch.statementSt") return between(-24, 24);
    if (name.rfind("pitch.", 0) == 0) return between(0, 24);
    if (name == "microprosody.strength") return between(0, 4);
    if (name == "microprosody.decayMs" || name == "microprosody.leadMs") return between(0, 1000);
    if (name.rfind("microprosody.", 0) == 0) return between(-6, 6);
    return true;
}

void CheckRules(const Json& data, const Json& defaults, const std::string& prefix = {})
{
    for (const auto& field : data.items()) {
        const auto name = prefix + field.key();
        if (!defaults.contains(field.key())) throw std::runtime_error("未対応の項目です。 " + name);
        const auto& model = defaults.at(field.key());
        if (model.is_object() && field.value().is_object())
            CheckRules(field.value(), model, name + ".");
        else if (model.is_number()) {
            if (!field.value().is_number() || !RuleValue(name, field.value().get<double>()))
                throw std::runtime_error(name + " の数値が許容範囲外です。");
        } else if (model != field.value())
            throw std::runtime_error(name + " の値が不正です。");
    }
}

void CheckProfile(const Character& character)
{
    if (character.duplicateId) throw std::runtime_error("キャラクターの ID が重複しています。");
    const auto path = character.folder / "profile.json";
    if (!fs::exists(path)) return; // Legacy characters can have just a voice.
    auto data = Read(path);
    if (data.contains("formatVersion") &&
        (!data.at("formatVersion").is_number_integer() || data.at("formatVersion") != 1))
        throw std::runtime_error("未対応のプロフィール形式です。");
    if (data.contains("formatVersion") && character.id.find_first_not_of(" \t\r\n") == std::string::npos)
        throw std::runtime_error("キャラクターの ID がありません。");
    for (auto key : {"ID", "name", "version", "defaultVoiceId"})
        if (data.contains(key) && !data.at(key).is_string())
            throw std::runtime_error(std::string(key) + " に文字列が必要です。");
    if (!character.defaultVoiceId.empty() && std::none_of(character.voices.begin(), character.voices.end(),
        [&](const auto& voice) { return voice.CanBeDefault() && voice.id == character.defaultVoiceId; }))
        throw std::runtime_error("既定の話し方を特定できません。");
}

struct Checks {
    size_t issues = 0;
    std::string details;

    void Problem(const Path& path, const std::string& reason) {
        ++issues;
        if (issues <= 50) details += path.u8string() + "\n" + reason + "\n\n";
    }

    template<class Check>
    void File(const Path& path, Check check) {
        try {
            check();
        } catch (const std::exception& error) {
            Problem(path, error.what());
        }
    }

    Result Row(const std::string& label, std::string summary, const std::string& advice) const {
        if (!issues) return {label, summary, details};
        summary += "　要確認 " + std::to_string(issues) + " 件";
        return {label, summary, advice + "\n\n" + details + (issues > 50 ? "先頭の 50 件を表示しています。" : ""),
                State::Warning};
    }
};

// Ask Windows for directory creation rights without creating a test file.
// For a folder created on first use, check the nearest existing parent.
void WriteAccess(Checks& checks, Path dir, bool createsFolders = true)
{
    const auto requested = dir;
    std::error_code ec;
    while (dir.is_absolute() && dir != dir.root_path() && !fs::exists(dir, ec) && !ec)
        dir = dir.parent_path();
    if (!dir.is_absolute() || !fs::is_directory(dir, ec)) {
        checks.Problem(requested, "保存先を確認できません。");
        return;
    }
    const DWORD rights = dir != requested ? FILE_ADD_SUBDIRECTORY :
        FILE_ADD_FILE | (createsFolders ? FILE_ADD_SUBDIRECTORY : 0);
    HANDLE handle = CreateFileW(dir.c_str(), rights, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const auto error = GetLastError();
        checks.Problem(requested, "作成権限を確認できません。Windows エラー " + std::to_string(error));
    } else {
        CloseHandle(handle);
    }
}

void Characters(Report& report, const Path& root, const Path& browser, Checks& access)
{
    const auto folder = browser / "voices";
    if (!browser.is_absolute() || !fs::exists(folder)) {
        report.push_back({"キャラクター", "未導入", "voices がありません。キャラクターを作成するか、参照先を確認してください。",
                          State::Info});
        report.push_back({"声・韻律ファイル", "対象なし", "キャラクターの導入後に再診断してください。", State::Info});
        return;
    }
    const auto catalog = ReadVoiceCatalog(browser);
    maker::Version newest{};
    if (root.is_absolute())
        for (const auto& item : maker::Candidates(root, "NesoraFuruLib.dll", Json::object()))
            newest = std::max(newest, item.first);
    Checks profiles, files;
    const auto defaults = Json::parse(initialProsody);
    size_t count = 0, fallback = 0;
    WriteAccess(access, folder);
    for (const auto& path : catalog.unreadable)
        files.Problem(path, "声を読み込めません。voice.json の有無、JSON の形式とアクセス権限を確認してください。");
    for (const auto& character : catalog.characters) {
        WriteAccess(access, character.folder);
        profiles.File(character.folder / "profile.json", [&] { CheckProfile(character); });
        for (const auto& voice : character.voices) {
            ++count;
            if (voice.folder != character.folder) WriteAccess(access, voice.folder, false);
            files.File(voice.folder / "voice.json", [&] { CheckVoice(newest, voice); });
            const auto path = voice.folder / "prosody.json";
            files.File(path, [&] {
                if (!fs::exists(path)) {
                    ++fallback;
                    return;
                }
                auto rules = Read(path);
                nesora::NormalizeProsody(rules);
                CheckRules(rules, defaults);
            });
        }
    }
    profiles.details += "参照先　" + folder.u8string();
    files.details += "韻律ファイルを省略し、本体の初期値を使う話し方　" + std::to_string(fallback) + " 件";
    report.push_back(profiles.Row("キャラクター", std::to_string(catalog.characters.size()) + " 件",
        "「キャラクターを編集」でプロフィールや既定の話し方を確認してください。"));
    report.push_back(files.Row("声・韻律ファイル", "話し方 " + std::to_string(count) + " 件",
        "該当ファイルの内容を確認し、必要に応じて元の配布ファイルから復元してください。"));
}

} // namespace

Report Inspect(const Path& installation, const Path& characters, const Path& preferences)
{
    Report report;
    try {
        Packages(report, installation);
    } catch (const std::exception& error) {
        report.push_back({"本体・辞書・アプリ", "確認できません", error.what(), State::Warning});
    }
    Checks access;
    WriteAccess(access, installation);
    WriteAccess(access, installation / "settings", false);
    WriteAccess(access, preferences, false);
    if (characters != installation) WriteAccess(access, characters);
    try {
        Characters(report, installation, characters, access);
    } catch (const std::exception& error) {
        report.push_back({"キャラクター・声・韻律", "確認できません", error.what(), State::Warning});
    }
    access.details += "導入先・本体設定・キャラクター・ユーザー設定の保存先を確認しました。\n"
                      "未作成の場所は親フォルダーで確認します。既存ファイルの上書きや削除は試しません。";
    report.push_back(access.Row("書き込み権限", access.issues ? "保存先" : "作成権限あり",
        "更新や編集を行う場合は、書き込み可能な場所とフォルダーのアクセス権限を確認してください。"));
    return report;
}
} // namespace diagnostics
