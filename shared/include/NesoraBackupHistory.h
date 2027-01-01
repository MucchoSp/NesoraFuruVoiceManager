// SPDX-License-Identifier: MIT
#pragma once

#include "NesoraMakerBackups.h"
#include <wx/dirdlg.h>
#include <wx/filedlg.h>
#include <wx/listctrl.h>
#include <functional>

namespace nesora::backups {
inline wxString DateLabel(const fs::path& path)
{
    const auto stamp = wxString::FromUTF8(path.filename().u8string()).AfterFirst('-');
    auto time = stamp.AfterFirst('_').Left(12); // HH-MM-SS.mmm
    time.Replace("-", ":");
    return stamp.BeforeFirst('_') + " " + time;
}

inline std::string Read(const fs::path& path)
{
    if (!fs::is_regular_file(fs::symlink_status(path)))
        throw std::runtime_error("バックアップファイルが見つかりません。");
    auto bytes = dialogs::ReadSnapshot(path);
    if (!bytes) throw std::runtime_error("バックアップを読み込めません。");
    return std::move(*bytes);
}

// History is keyed by the original path. Allow typing it even if its parent is gone.
inline fs::path ChooseOriginal(wxWindow* owner, Kind kind, const fs::path& initial)
{
    wxDialog dialog(owner, wxID_ANY, wxS("バックアップから復旧"));
    theme::Page(&dialog);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    const int gap = dialog.FromDIP(theme::gap);
    layout->Add(theme::Label(&dialog, kind == Kind::Voice
        ? wxS("元の voice.json または話し方のフォルダーを指定してください。")
        : wxS("元の韻律ファイルのパスを指定してください。"), theme::Type::Body), 0, wxBOTTOM, gap);
    layout->Add(theme::Label(&dialog, wxS("削除済みでも、元のパスを入力すると履歴を探せます。"),
                             theme::Type::Note), 0, wxBOTTOM, gap);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto* input = new wxTextCtrl(&dialog, wxID_ANY, wxString::FromUTF8(initial.u8string()),
                                 wxDefaultPosition, dialog.FromDIP(wxSize(440, -1)));
    auto* browse = theme::Button(&dialog, wxS("参照…"));
    row->Add(input, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    row->Add(browse);
    layout->Add(row, 0, wxEXPAND | wxBOTTOM, gap);
    browse->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        const auto dir = wxString::FromUTF8(initial.parent_path().u8string());
        if (kind == Kind::Voice) {
            wxDirDialog picker(&dialog, wxS("元の話し方のフォルダーを選択"), dir, wxDD_DIR_MUST_EXIST);
            if (picker.ShowModal() == wxID_OK)
                input->ChangeValue(wxFileName(picker.GetPath(), "voice.json").GetFullPath());
        } else {
            wxFileDialog picker(&dialog, wxS("元の韻律ファイルを選択"), dir, "prosody.json",
                                "JSON (*.json)|*.json", wxFD_OPEN);
            if (picker.ShowModal() == wxID_OK) input->ChangeValue(picker.GetPath());
        }
    });
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->AddStretchSpacer();
    auto* show = theme::Button(&dialog, wxS("履歴を表示"), wxID_OK);
    buttons->Add(show, 0, wxRIGHT, gap);
    buttons->Add(theme::Button(&dialog, wxS("キャンセル"), wxID_CANCEL));
    layout->Add(buttons, 0, wxEXPAND);
    dialog.SetSizerAndFit(theme::Padded(&dialog, layout));
    show->SetDefault();
    while (dialog.ShowModal() == wxID_OK) {
        auto text = input->GetValue().Trim().Trim(false);
        if (text.StartsWith("\"") && text.EndsWith("\"") && text.size() >= 2)
            text = text.Mid(1, text.size() - 2);
        auto path = fs::u8path(text.utf8_string()).lexically_normal();
        if (path.is_absolute()) {
            std::error_code ec;
            if (fs::is_directory(path, ec) || (kind == Kind::Voice &&
                    wxString::FromUTF8(path.filename().u8string()).CmpNoCase("voice.json") != 0))
                path /= kind == Kind::Voice ? "voice.json" : "prosody.json";
            if (!path.filename().empty()) return path;
        }
        feedback::Error(owner, wxS("元のパスを確認できません"), wxS("元の場所をフルパスで指定してください。"),
                        wxS("「参照」から場所を選択することもできます。"));
    }
    return {};
}

inline fs::path ChooseCopy(wxWindow* owner, Kind kind, const fs::path& original)
{
    const auto dir = wxString::FromUTF8(original.parent_path().u8string());
    if (kind == Kind::Voice) {
        wxDirDialog picker(owner, wxS("声の復元先フォルダーを選択または作成"), dir);
        if (picker.ShowModal() != wxID_OK) return {};
        const auto folder = fs::u8path(picker.GetPath().utf8_string());
        if (wxString::FromUTF8(folder.filename().u8string()).CmpNoCase("voices") == 0 ||
            fs::is_directory(folder / "voices") || fs::exists(folder / "profile.json"))
            throw std::runtime_error("話し方を保存する新しいフォルダーを選んでください。");
        return folder / "voice.json";
    }
    wxFileDialog picker(owner, wxS("韻律の復元先を選択"), dir,
        wxString::FromUTF8(original.stem().u8string()) + wxS("-復元.json"), "JSON (*.json)|*.json", wxFD_SAVE);
    if (picker.ShowModal() != wxID_OK) return {};
    wxFileName file(picker.GetPath());
    if (!file.HasExt()) file.SetExt("json");
    if (file.GetExt().CmpNoCase("json") != 0 || file.GetFullName().CmpNoCase("voice.json") == 0 ||
        file.GetFullName().CmpNoCase("profile.json") == 0)
        throw std::runtime_error("声やプロフィールと異なる JSON ファイル名を指定してください。");
    return fs::u8path(file.GetFullPath().utf8_string());
}

inline void CheckCopy(Kind kind, const fs::path& original, const fs::path& dest)
{
    if (Directory(kind, original) == Directory(kind, dest) || dialogs::SameFile(original, dest))
        throw std::runtime_error("元の保存先には復元できません。別の保存先を選んでください。");
    if (fs::exists(fs::symlink_status(dest)))
        throw std::runtime_error("復元先にファイルがあります。既存のファイルを上書きしない場所を選んでください。");
}

inline void ShowHistory(wxWindow* owner, Kind kind, const fs::path& target, const wxString& name, bool dirty,
                        const Policy& policy,
                        const std::function<wxString(const std::string&)>& describe,
                        const std::function<void(const std::string&)>& restore = {})
{
    wxDialog dialog(owner, wxID_ANY, wxS("バックアップ履歴"), wxDefaultPosition, wxDefaultSize,
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    theme::Page(&dialog);
    const int gap = dialog.FromDIP(theme::gap);
    auto* box = new wxBoxSizer(wxVERTICAL);
    auto* heading = theme::Label(&dialog, {}, theme::Type::Section, wxST_ELLIPSIZE_END);
    heading->SetLabelText(name);
    heading->SetToolTip(wxString::FromUTF8(target.u8string()));
    box->Add(heading, 0, wxEXPAND | wxBOTTOM, gap);
    auto* note = theme::Label(&dialog, {}, theme::Type::Body);
    box->Add(note, 0, wxEXPAND | wxBOTTOM, gap);
    auto* list = new wxListCtrl(&dialog, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                wxLC_REPORT | wxLC_SINGLE_SEL | wxLC_HRULES);
    list->SetMinSize(dialog.FromDIP(wxSize(500, 140)));
    list->AppendColumn(wxS("バックアップ日時"), wxLIST_FORMAT_LEFT, dialog.FromDIP(200));
    list->AppendColumn(kind == Kind::Voice ? wxS("声の名前・話し方・バージョン") : wxS("韻律の設定"));
    list->Bind(wxEVT_SIZE, [list](wxSizeEvent& e) {
        list->SetColumnWidth(1, std::max(list->FromDIP(260), list->GetClientSize().x - list->GetColumnWidth(0)));
        e.Skip();
    });
    box->Add(list, 1, wxEXPAND | wxBOTTOM, gap);
    box->Add(theme::Label(&dialog, restore
                          ? wxS("「復元」は編集中の内容を戻します。保存するまで元のファイルは変わりません。")
                          : wxS("別の場所に新しいファイルを作成します。元のファイルと編集中の内容は変わりません。"),
                          theme::Type::Note), 0, wxBOTTOM, gap);
    auto* actions = new wxBoxSizer(wxHORIZONTAL);
    auto* folder = theme::Button(&dialog, wxS("フォルダーを開く"));
    auto* remove = theme::Button(&dialog, wxS("削除…"));
    auto* copy = theme::Button(&dialog, wxS("別の場所に復元…"));
    auto* load = theme::Button(&dialog, wxS("復元"));
    auto* close = theme::Button(&dialog, wxS("閉じる"), wxID_CANCEL);
    actions->Add(folder, 0, wxRIGHT, gap);
    actions->Add(remove);
    actions->AddStretchSpacer();
    actions->Add(copy, 0, wxRIGHT, gap);
    actions->Add(load, 0, wxRIGHT, gap);
    remove->Show(bool(restore));
    load->Show(bool(restore));
    actions->Add(close);
    box->Add(actions, 0, wxEXPAND);
    dialog.SetSizer(theme::Padded(&dialog, box));

    fs::path directory;
    std::vector<fs::path> entries;
    auto selected = [&] { return list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); };
    auto enable = [&] {
        const auto row = selected();
        remove->Enable(restore && row >= 0);
        const bool valid = row >= 0 && list->GetItemData(row) != 0;
        load->Enable(restore && valid);
        copy->Enable(valid);
    };
    auto reload = [&] {
        entries = Entries(directory);
        list->DeleteAllItems();
        note->SetLabel((entries.empty() ? wxString(wxS("まだ履歴はありません。")) :
                                         wxString(wxS("上書き前の内容を新しい順に表示しています。"))) +
            (policy.enabled ? wxString::Format(wxS("保存時に最新%d世代を保持します。"), policy.generations)
                            : wxString(wxS("自動バックアップはオフです。"))));
        for (const auto& path : entries) {
            const auto row = list->InsertItem(list->GetItemCount(), DateLabel(path));
            try {
                list->SetItem(row, 1, describe(Read(path)).BeforeFirst('\n'));
                list->SetItemData(row, 1);
            } catch (const std::exception&) {
                list->SetItem(row, 1, wxS("読み込めません。ファイルの形式を確認してください。"));
            }
        }
        if (!entries.empty()) {
            long first = 0;
            while (!restore && first < list->GetItemCount() && !list->GetItemData(first)) ++first;
            if (first == list->GetItemCount()) first = 0;
            list->SetItemState(first, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
            list->EnsureVisible(first);
        }
        enable();
        dialog.Layout();
    };
    try {
        directory = Directory(kind, target);
        reload();
    } catch (const std::exception& e) {
        feedback::Error(owner, wxS("バックアップ履歴を開けません"), wxString::FromUTF8(e.what()),
                        wxS("保存先とアクセス権を確認してください。"));
        return;
    }
    list->Bind(wxEVT_LIST_ITEM_SELECTED, [&](wxListEvent&) { enable(); });
    list->Bind(wxEVT_LIST_ITEM_DESELECTED, [&](wxListEvent&) { enable(); });
    folder->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        try {
            fs::create_directories(directory);
            if (!wxLaunchDefaultApplication(wxString::FromUTF8(directory.u8string())))
                throw std::runtime_error("フォルダーを開けません。");
        } catch (const std::exception& e) {
            feedback::Error(&dialog, wxS("保存先を開けません"), wxString::FromUTF8(e.what()),
                            wxS("保存先とアクセス権を確認してください。"), wxString::FromUTF8(directory.u8string()));
        }
    });
    remove->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        if (!restore || selected() < 0) return;
        const auto path = entries.at(selected());
        if (!dialogs::Confirm(&dialog, wxS("バックアップの削除"),
                DateLabel(path) + wxS(" のバックアップを削除しますか？"), wxS("削除"),
                wxS("削除したバックアップは元に戻せません。編集中のファイルは残ります。"))) return;
        try {
            if (fs::is_regular_file(fs::symlink_status(path))) fs::remove(path);
            reload();
        } catch (const std::exception& e) {
            feedback::Error(&dialog, wxS("バックアップを整理できません"), wxString::FromUTF8(e.what()),
                            wxS("ファイルの場所とアクセス権を確認し、履歴を開き直してください。"));
        }
    });
    copy->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        if (selected() < 0) return;
        try {
            const auto path = entries.at(selected());
            const auto bytes = Read(path);
            const auto description = describe(bytes);
            const auto dest = ChooseCopy(&dialog, kind, target);
            if (dest.empty()) return;
            CheckCopy(kind, target, dest);
            const auto output = wxString::FromUTF8(dest.u8string());
            auto details = DateLabel(path) + "\n" + description + wxS("\n\n復元先　") + output;
            if (kind == Kind::Voice)
                details += wxS("\n\n声の ID は変更しません。規約や韻律は含まれません。\n同じ ID の声を重複して登録しないでください。");
            if (!dialogs::Confirm(&dialog, wxS("復元先の確認"), wxS("このバックアップを別の場所に復元しますか？"),
                                  wxS("復元"), details)) return;
            {
                const DirectoryLock lock(dest.parent_path());
                CheckCopy(kind, target, dest);
                if (Read(path) != bytes || !dialogs::WriteIfUnchanged(dest, bytes, std::nullopt))
                    throw std::runtime_error("確認中にバックアップまたは復元先が変更されました。");
            }
            dialog.EndModal(wxID_OK);
            feedback::Info(owner, wxS("バックアップを復元しました。　") + output);
        } catch (const std::exception& e) {
            feedback::Error(&dialog, wxS("バックアップを復元できません"), wxString::FromUTF8(e.what()),
                            wxS("バックアップと復元先を確認してください。"));
        }
    });
    load->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        if (!restore || selected() < 0) return;
        try {
            const auto path = entries.at(selected());
            if (dirty && !dialogs::Confirm(&dialog, wxS("未保存の変更"),
                    wxS("編集中の内容をバックアップで置き換えますか？"), wxS("置き換えて復元"),
                    DateLabel(path) + wxS(" の内容に戻します。未保存の調整は失われます。"))) return;
            restore(Read(path));
            dialog.EndModal(wxID_OK);
        } catch (const std::exception& e) {
            feedback::Error(&dialog, wxS("バックアップを復元できません"), wxString::FromUTF8(e.what()),
                            wxS("別の履歴を選ぶか、バックアップファイルを確認してください。"));
        }
    });
    dialog.SetMinClientSize(dialog.GetSizer()->GetMinSize());
    dialog.SetClientSize(dialog.FromDIP(wxSize(660, 402)));
    dialog.CentreOnParent();
    dialog.ShowModal();
}
}
