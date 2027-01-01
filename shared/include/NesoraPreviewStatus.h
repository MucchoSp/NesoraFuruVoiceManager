// SPDX-License-Identifier: MIT
#pragma once
#include "NesoraMakerEngine.h"
#include "NesoraDialogs.h"
#include "NesoraStyle.h"

namespace nesora::makerui {
struct PreviewStatus {
    using Path = std::filesystem::path;
    wxString engine, dictionary, voice, rules, detail;
    Path manager;
    bool ready = false;

    static bool Present(const Path& path)
    {
        std::error_code ec;
        return path.is_absolute() && std::filesystem::is_regular_file(path, ec);
    }

    // Resolve candidates exactly as the worker does, without loading a DLL in the UI process.
    static PreviewStatus Check(bool voiceMaker, const Path& voicePath, const nlohmann::json& data,
                               const Path& customDictionary, bool paired)
    {
        PreviewStatus result;
        const auto root = maker::Installation();
        const auto dict = voiceMaker ? root / "dictionaries/open_jtalk_dic_utf_8-1.11" : customDictionary;
        if (root.is_absolute()) result.manager = root / "NesoraVoiceManager.exe";
        auto pathText = [](const Path& p) {
            return p.is_absolute() ? wxString::FromUTF8(p.u8string()) : wxString(wxS("未設定"));
        };
        const bool hasVoice = !voicePath.empty() && data.is_object() && data.contains("formants") && data["formants"].is_object() &&
                              data.contains("consonants") && data["consonants"].is_object();
        result.voice = hasVoice ? (voiceMaker ? wxS("声 編集中") : paired ? wxS("声 連携中") : wxS("声 選択済み"))
                                : voicePath.empty() ? wxS("声 未選択") : wxS("声 読み込み不可");
        auto add = [&](const wxString& label, const wxString& message) {
            result.detail += label + "\n" + message + "\n\n";
        };
        bool hasEngine = false;
        try {
            const auto dll = std::filesystem::u8path(wxDynamicLibrary::CanonicalizeName("NesoraFuruLib").utf8_string());
            if (root.is_absolute()) {
                const auto candidates = maker::Candidates(root, dll, data);
                if (!candidates.empty()) {
                    const auto dir = candidates.front().second;
                    result.engine = wxS("本体候補 ") + wxString::FromUTF8(dir.filename().u8string());
                    add(result.engine, pathText(dir / dll));
                    hasEngine = true;
                }
            }
            if (!hasEngine) {
                result.engine = root.empty() ? wxS("本体 未登録") : wxS("対応本体なし");
                add(result.engine, wxS("ボイスマネージャーで声の最低対応版を満たす本体を確認してください。\n") +
                                   pathText(root / "nesora"));
            }
        } catch (const std::exception& e) {
            result.engine = wxS("本体設定を確認");
            add(result.engine, wxString::FromUTF8(e.what()));
        }
        wxString missing;
        for (const auto* file : {"sys.dic", "unk.dic", "matrix.bin", "char.bin"})
            if (!Present(dict / file)) missing += " " + wxString::FromUTF8(file);
        result.dictionary = missing.empty() ? wxS("辞書 あり") : wxS("辞書 不足");
        auto info = pathText(dict);
        if (!missing.empty()) {
            info += wxS("\n不足しているファイル") + missing;
            info += voiceMaker ? wxS("\nボイスマネージャーで辞書を確認してください。")
                               : wxS("\n「設定」から Open JTalk の辞書を選んでください。");
        }
        add(result.dictionary, info);
        add(result.voice, pathText(voicePath) + (hasVoice ? wxS("") : voiceMaker ?
            wxS("\n編集する声を開いてください。") : wxS("\n「声を選ぶ」から voice.json を選んでください。")));
        bool validRules = true;
        if (!voiceMaker || paired) {
            result.rules = voiceMaker ? wxS("韻律 連携中") : wxS("韻律 編集中");
            add(result.rules, wxS("制作器で調整中の設定を使用します。"));
        } else {
            const auto path = voicePath.parent_path() / "prosody.json";
            std::error_code ec;
            if (voicePath.empty() || (!std::filesystem::exists(path, ec) && !ec)) {
                result.rules = wxS("韻律 初期値");
                add(result.rules, wxS("韻律ファイルがない場合は本体の初期値を使用します。"));
            } else {
                auto rules = styles::Metadata(path);
                try {
                    NormalizeProsody(rules);
                    validRules = rules.at("type") == "rule";
                } catch (const std::exception&) { validRules = false; }
                result.rules = validRules ? wxS("韻律 保存済み") : wxS("韻律 読み込み不可");
                add(result.rules, pathText(path));
            }
        }
        result.ready = hasEngine && missing.empty() && hasVoice && validRules;
        return result;
    }

    void Show(wxWindow* owner, const wxString& link, const wxString& actual) const
    {
        const auto body = detail + link + "\n" + actual +
            wxS("\n候補はファイルと互換性情報から選びます。実際の読み込みは解析・試聴時に行います。");
        const auto caption = wxS("試聴環境");
        const auto title = ready ? wxS("試聴に必要なファイルを確認しました") : wxS("試聴環境を確認してください");
        if (!Present(manager)) {
            dialogs::Message(owner, caption, title, body, {});
            return;
        }
        if (!dialogs::Confirm(owner, caption, title, wxS("ボイスマネージャーを開く"), body)) return;
        const auto exe = wxString::FromUTF8(manager.u8string());
        const wchar_t* args[] = {exe.wc_str(), nullptr};
        if (!wxExecute(args, wxEXEC_ASYNC))
            feedback::Error(owner, wxS("ボイスマネージャーを起動できません"), exe,
                            wxS("インストール先を確認してください。"));
    }
};
}
