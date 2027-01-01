// SPDX-License-Identifier: MIT
#include "Diagnostics.h"
#include "Packages.h"
#include "PackageVersion.h"
#include "VoiceCatalog.h"
#include <NesoraAppInfo.h>

namespace diagnostics {
namespace {
std::string Component(const packages::Item& item)
{
    if (item.status == "未導入") return "未導入";
    if (!item.managed) return item.filesChecked ? "導入済み（版不明）" : "確認できません";
    if (packages::Version(item.version).empty()) return "版不明";
    return item.version + (item.filesChecked ? "" : "（要確認）");
}

std::string Components(const Path& installation)
{
    std::string voice = "確認できません", prosody = voice, dictionary = voice;
    std::string engines, selection = "確認できません";
    try {
        packages::EngineDefaults defaults;
        const auto items = packages::Scan(installation, &defaults);
        for (const auto& item : items) {
            if (item.slot == "voice-maker") voice = Component(item);
            if (item.slot == "prosody-maker") prosody = Component(item);
            if (item.slot == "dictionary/open_jtalk_dic_utf_8-1.11") dictionary = Component(item);
            if (!item.engine || packages::Version(item.version, "0-4.").empty()) continue;
            if (!engines.empty()) engines += "、";
            engines += item.version;
            if (!item.filesChecked) engines += "（要確認）";
            else if (!item.compatible) engines += "（非対応）";
        }
        if (engines.empty()) engines = "未導入";
        const bool automatic = defaults.selected.empty() || !defaults.warning.empty();
        const auto& version = automatic ? defaults.automatic : defaults.selected;
        selection = automatic ? "自動" : "指定";
        selection += packages::Version(version, "0-4.").empty() ? "（対応版なし）" : "（" + version + "）";
        if (!defaults.warning.empty()) selection += "・設定要確認";
    } catch (const std::exception&) {
        // Errors may include absolute paths or user-authored JSON. Never copy them.
        engines = "確認できません";
    }
    return "声制作器　" + voice + "\n韻律制作器　" + prosody +
           "\n音諳本体　" + engines + "\n本体の既定版　" + selection +
           "\nOpen JTalk 辞書 1.11（配布版）　" + dictionary;
}

std::string Counts(const Path& characters)
{
    if (characters.is_absolute()) {
        try {
            const auto catalog = std::filesystem::exists(characters / "voices")
                ? ReadVoiceCatalog(characters) : VoiceCatalog{};
            size_t styles = 0;
            for (const auto& character : catalog.characters) styles += character.voices.size();
            auto text = "キャラクター数　" + std::to_string(catalog.characters.size()) +
                        "\n話し方数　" + std::to_string(styles);
            if (!catalog.unreadable.empty())
                text += "\n読み込み不可　" + std::to_string(catalog.unreadable.size()) + " 件";
            return text;
        } catch (const std::exception&) {
            // Preserve the rest of the report if the selected folder is inaccessible.
        }
    }
    return "キャラクター数　確認できません\n話し方数　確認できません";
}
} // namespace

std::string EnvironmentInfo(const Path& installation, const Path& characters)
{
    // Use the running binary's version even if its package record is absent or stale.
    auto report = std::string("ボイスマネージャー　") + nesora::app::version + "\n" + Components(installation);
    if (!characters.empty()) report += "\n\n" + Counts(characters);
    return report;
}
} // namespace diagnostics
