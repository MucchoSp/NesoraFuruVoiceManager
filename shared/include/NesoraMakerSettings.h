// SPDX-License-Identifier: MIT
#pragma once
#include "NesoraMakerBackups.h"
#include "NesoraPreferences.h"
#include <wx/spinctrl.h>
#include <wx/dcscreen.h>
#include <climits>
#include <functional>
#include <initializer_list>
#include <memory>

namespace nesora::makerui {
class MakerSettings {
    using Path = std::filesystem::path;
    static constexpr int recentLimit = 9;
    static constexpr int maxGenerations = 100;
    const backups::Kind kind_;
    const char* FileName() const
    {
        return kind_ == backups::Kind::Voice ? "voice-maker.json" : "prosody-maker.json";
    }
    // Track these independently. Clearing a list is a change even if its
    // checkbox stays on. A window from before an off/on cycle is stale too.
    struct Retention {
        bool enabled = false;
        int revision = 0;
        bool Matches(const Retention& other) const
        {
            return enabled == other.enabled && revision == other.revision;
        }
    };
    static Retention TextState(const Preferences& p)
    {
        return {p.Flag("rememberText"), p.Integer("textRevision", 0, INT_MAX, 0)};
    }
    static Retention RecentState(const Preferences& p)
    {
        return {p.Flag("rememberRecent", true), p.Integer("recentRevision", 0, INT_MAX, 0)};
    }
    Retention textState_, recentState_;
    bool resetText_ = false, clearRecent_ = false;

    // A passive save must not restore text or paths removed by a different
    // process. Preserve the newer values without replacing the active editor.
    static bool Merge(nlohmann::json& data, const Preferences& disk, Retention& seen,
                      Retention latest, const char* flag, const char* revision,
                      std::initializer_list<const char*> keys, bool clear = false)
    {
        const bool enabled = data.at(flag).get<bool>();
        if (enabled != seen.enabled || (clear && latest.enabled)) {
            seen = {enabled, latest.revision == INT_MAX ? 1 : latest.revision + 1};
        } else if (!seen.Matches(latest)) {
            data[flag] = latest.enabled;
            for (const auto key : keys) {
                data.erase(key);
                if (latest.enabled) {
                    data[key] = disk.Text(key);
                }
            }
            data[revision] = latest.revision;
            return false;
        }
        data[revision] = seen.revision;
        return true;
    }
    wxSize initial_;
    bool rememberWindow_ = true, rememberRecent_ = true;
    std::vector<Path> recent_;
    wxMenu* recentMenu_ = nullptr;

    void RefreshRecent()
    {
        while (recentMenu_->GetMenuItemCount())
            recentMenu_->Destroy(recentMenu_->FindItemByPosition(0));
        if (recent_.empty()) {
            recentMenu_->Append(wxID_ANY, rememberRecent_ ? wxS("履歴はありません") :
                                                        wxS("履歴の記憶はオフです"))->Enable(false);
            return;
        }
        int id = wxID_FILE1;
        for (const auto& path : recent_) {
            auto text = wxString::FromUTF8(path.u8string());
            auto label = wxControl::Ellipsize(text, wxScreenDC(), wxELLIPSIZE_MIDDLE, 520);
            label.Replace("&", "&&");
            recentMenu_->Append(id++, label, text);
        }
    }

    void OpenBackups(wxWindow* parent) const
    {
        try {
            const auto folder = backups::Root(kind_);
            std::filesystem::create_directories(folder);
            if (!wxLaunchDefaultApplication(wxString::FromUTF8(folder.u8string())))
                throw std::runtime_error("フォルダーを開けません。");
        } catch (const std::exception& e) {
            feedback::Error(parent, wxS("保存先を開けません"), wxString::FromUTF8(e.what()),
                            wxS("保存先とアクセス権を確認してください。"));
        }
    }

public:
    Preferences prefs;
    backups::Policy backup;
    explicit MakerSettings(backups::Kind kind)
        : kind_(kind), prefs(FileName())
    {
        backup.enabled = prefs.Flag("autoBackup", true);
        backup.generations = prefs.Integer("backupGenerations", 1, maxGenerations, backup.generations);
        rememberWindow_ = prefs.Flag("rememberWindow", true);
        textState_ = TextState(prefs);
        recentState_ = RecentState(prefs);
        rememberRecent_ = recentState_.enabled;
        if (rememberRecent_) recent_ = prefs.RecentFiles(recentLimit);
    }

    void RestoreWindow(wxFrame* frame, wxSize initial)
    {
        initial_ = initial;
        prefs.Restore(frame, initial, rememberWindow_);
    }

    void BindRecentMenu(wxMenu* menu, std::function<void(Path)> open)
    {
        recentMenu_ = menu;
        recentMenu_->Bind(wxEVT_MENU, [this, open](wxCommandEvent& e) {
            const size_t index = e.GetId() - wxID_FILE1;
            if (index < recent_.size()) open(recent_[index]);
        }, wxID_FILE1, wxID_FILE9);
        RefreshRecent();
    }

    void Record(const Path& path)
    {
        if (!rememberRecent_ || path.empty()) return;
        recent_.erase(std::remove(recent_.begin(), recent_.end(), path), recent_.end());
        recent_.insert(recent_.begin(), path);
        if (recent_.size() > recentLimit) recent_.resize(recentLimit);
        RefreshRecent();
    }

    bool Save(wxFrame* frame, nlohmann::json data)
    {
#ifdef __WXMSW__
        // Serialize the read/merge/commit even when two windows exit together.
        const auto name = kind_ == backups::Kind::Voice ? L"Local\\NesoraFuru.VoiceMaker.Settings"
                                                        : L"Local\\NesoraFuru.ProsodyMaker.Settings";
        std::unique_ptr<void, decltype(&CloseHandle)> mutex(CreateMutexW(nullptr, FALSE, name), CloseHandle);
        if (!mutex) return false;
        const DWORD wait = WaitForSingleObject(mutex.get(), 2000);
        if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) return false;
        std::unique_ptr<void, decltype(&ReleaseMutex)> unlock(mutex.get(), ReleaseMutex);
#endif
        const Preferences disk(FileName());
        auto text = textState_, history = recentState_;
        data["autoBackup"] = backup.enabled;
        data["backupGenerations"] = backup.generations;
        data["rememberWindow"] = rememberWindow_;
        data["rememberRecent"] = rememberRecent_;
        Merge(data, disk, text, TextState(disk), "rememberText", "textRevision",
              {"normalText", "aquesText"}, resetText_);
        const bool ownHistory = Merge(data, disk, history, RecentState(disk), "rememberRecent",
                                      "recentRevision", {"directory", "voice"}, clearRecent_);
        if (data.at("rememberRecent").get<bool>()) {
            const auto& entries = ownHistory ? recent_ : disk.RecentFiles(recentLimit);
            for (const auto& path : entries) data["recent"].push_back(path.u8string());
        } else {
            data.erase("directory");
            data.erase("voice");
        }
        if (!disk.Save(frame, std::move(data), rememberWindow_)) return false;
        textState_ = text;
        recentState_ = history;
        resetText_ = clearRecent_ = false;
        return true;
    }

    bool Edit(wxFrame* frame, wxMenuItem* rememberText, const std::function<void()>& resetApp)
    {
        // Reflect opt-outs from other windows before showing the checkboxes.
        // Never opt an existing draft back in just because another window did.
        const Preferences disk(FileName());
        const auto textOnDisk = TextState(disk), historyOnDisk = RecentState(disk);
        if (!textOnDisk.enabled && textState_.enabled && rememberText->IsChecked()) {
            textState_ = textOnDisk;
            rememberText->Check(false);
        }
        if (!historyOnDisk.enabled && recentState_.enabled && rememberRecent_) {
            recentState_ = historyOnDisk;
            rememberRecent_ = false;
            recent_.clear();
            RefreshRecent();
        }
        wxDialog dialog(frame, wxID_ANY, wxS("制作器の設定"));
        theme::Page(&dialog);
        const int gap = dialog.FromDIP(theme::gap);
        auto* box = new wxBoxSizer(wxVERTICAL);
        auto section = [&](const wxString& name) {
            box->Add(theme::Label(&dialog, name, theme::Type::Section), 0, wxBOTTOM, gap);
        };
        auto check = [&](const wxString& label, bool value) {
            auto* control = new wxCheckBox(&dialog, wxID_ANY, label);
            control->SetValue(value);
            box->Add(control, 0, wxBOTTOM, gap);
            return control;
        };
        section(wxS("上書き保存"));
        auto* automatic = check(wxS("保存前に自動バックアップを作成する"), backup.enabled);
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        auto* count = new wxSpinCtrl(&dialog, wxID_ANY, {}, wxDefaultPosition, dialog.FromDIP(wxSize(84, -1)),
                                     wxSP_ARROW_KEYS, 1, maxGenerations, backup.generations);
        count->SetName(wxS("バックアップ保持世代数"));
        count->Enable(backup.enabled);
        automatic->Bind(wxEVT_CHECKBOX, [=](wxCommandEvent&) { count->Enable(automatic->IsChecked()); });
        row->Add(theme::Label(&dialog, wxS("保持する世代数"), theme::Type::Body), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        row->Add(count, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        row->AddStretchSpacer();
        auto* folder = theme::Button(&dialog, wxS("バックアップフォルダーを開く"));
        folder->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) { OpenBackups(&dialog); });
        row->Add(folder);
        box->Add(row, 0, wxEXPAND | wxBOTTOM, gap);
        box->Add(theme::Label(&dialog, wxS("1～100世代。次にそのファイルを上書きしたときに整理します。"),
                              theme::Type::Note), 0, wxBOTTOM, gap * 2);
        section(wxS("次回の起動時"));
        auto* text = check(wxS("試聴文を次回も使う"), rememberText->IsChecked());
        auto* window = check(wxS("ウィンドウの位置とサイズを記憶する"), rememberWindow_);
        auto* recent = check(wxS("最近使用したファイルを記憶する（最大9件）"), rememberRecent_);
        auto* clear = theme::Button(&dialog, wxS("履歴を消去"));
        auto* position = theme::Button(&dialog, wxS("ウィンドウ位置をリセット"));
        auto* reset = theme::Button(&dialog, wxS("設定を初期化…"));
        auto* note = theme::Label(&dialog, wxS("履歴の消去や位置のリセットは「適用」で確定します。"), theme::Type::Note);
        bool clearHistory = false, resetWindow = false, defaults = false;
        clear->Enable(!recent_.empty());
        clear->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
            clearHistory = true;
            clear->Disable();
            clear->SetLabel(wxS("消去予定"));
        });
        position->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
            resetWindow = true;
            position->Disable();
            position->SetLabel(wxS("リセット予定"));
        });
        auto* tools = new wxBoxSizer(wxHORIZONTAL);
        tools->Add(clear, 0, wxRIGHT, gap);
        tools->Add(position);
        box->Add(tools, 0, wxBOTTOM, gap);
        box->Add(note, 0, wxEXPAND | wxBOTTOM, gap);
        auto* actions = new wxBoxSizer(wxHORIZONTAL);
        actions->Add(reset);
        actions->AddStretchSpacer();
        auto* apply = theme::Button(&dialog, wxS("適用"), wxID_OK);
        actions->Add(apply, 0, wxRIGHT, gap);
        actions->Add(theme::Button(&dialog, wxS("キャンセル"), wxID_CANCEL));
        box->Add(actions, 0, wxEXPAND);
        apply->SetDefault();
        reset->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
            if (!dialogs::Confirm(&dialog, wxS("設定の初期化"), wxS("この制作器の設定を初期状態に戻しますか？"),
                    wxS("初期化"), wxS("最近使用したファイルと記憶した試聴文を消去します。\n")
                                   wxS("編集中の内容とバックアップは残ります。"))) return;
            defaults = clearHistory = resetWindow = true;
            dialog.EndModal(wxID_OK);
        });
        dialog.SetSizerAndFit(theme::Padded(&dialog, box));
        dialog.CentreOnParent();
        if (dialog.ShowModal() != wxID_OK) return false;
        backup = defaults ? backups::Policy{} :
            backups::Policy{automatic->IsChecked(), std::clamp(count->GetValue(), 1, maxGenerations)};
        rememberWindow_ = defaults || window->IsChecked();
        rememberRecent_ = defaults || recent->IsChecked();
        rememberText->Check(!defaults && text->IsChecked());
        resetText_ |= defaults;
        clearRecent_ |= clearHistory;
        if (clearHistory || !rememberRecent_) recent_.clear();
        RefreshRecent();
        if (resetWindow) {
            frame->Maximize(false);
            prefs.Restore(frame, initial_, false);
        }
        if (defaults) resetApp();
        return true;
    }
};
}
