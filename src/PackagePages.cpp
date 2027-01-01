#include <NesoraTheme.h>
#include <NesoraFeedback.h>
#include "Packages.h"
#include <NesoraDialogs.h>
#include "InstallationLocation.h"
#include "ManagerMenus.h"

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/choicdlg.h>
#include <wx/notebook.h>
#include <NesoraPreferences.h>

bool ShowUpdates(wxWindow* parent, const packages::Path& root);

namespace {
namespace ui = nesora::theme;
wxString Text(const std::string& s) { return wxString::FromUTF8(s); }

class PackagePage final : public wxScrolledWindow {
    wxNotebook* book;
    std::shared_ptr<packages::Path> root;
    bool engines;
    wxStaticText* location;
    wxListCtrl* list;
    wxTextCtrl* details;
    std::vector<packages::Item> rows;
    std::string selected, selectedVersion;
    packages::EngineDefaults defaults;
    wxStaticText* defaultLabel = nullptr;
    wxButton *setDefault = nullptr, *resetDefault = nullptr;

    void ChangeDefault(bool automatic)
    {
        const auto version = automatic ? std::string() : selectedVersion;
        const auto question = automatic ? wxString(wxS("本体を自動選択に戻しますか？")) :
            Text(version + " を既定の本体にしますか？");
        wxString note = wxS("導入先　") + wxString(root->wstring()) +
            wxS("\n声の推奨版が使える場合は、そちらを優先します。\n声のファイルは変更しません。");
        if (!defaults.warning.empty() && defaults.selected.empty())
            note += wxS("\n読み取れない設定ファイルは退避して作り直します。");
        if (!nesora::dialogs::Confirm(this, wxS("本体の既定版"), question,
                automatic ? wxS("自動選択に戻す") : wxS("既定に設定"), note)) return;
        try {
            wxBusyCursor busy;
            packages::SetDefaultEngine(*root, version);
        } catch (const std::exception& e) {
            Reload();
            nesora::feedback::Error(this, wxS("既定版を変更できません"), Text(e.what()),
                wxS("導入先と設定フォルダーの書き込み権限を確認してください。"), wxString(root->wstring()));
            return;
        }
        Reload();
        nesora::feedback::Info(this, automatic ? wxString(wxS("本体を自動選択に戻しました。")) :
                               Text(version) + wxS(" を既定の本体に設定しました。"));
    }

    void UseSelected() { ChangeDefault(false); }
    void UseAutomatic() { ChangeDefault(true); }
    void CheckUpdates()
    {
        if (ShowUpdates(this, *root)) wxTheApp->GetTopWindow()->Close();
        else Reload();
    }

    void ShowDefault()
    {
        const auto candidate = defaults.automatic.empty() ? "対応版なし" : defaults.automatic;
        std::string label = "既定の本体　";
        if (!defaults.selected.empty()) label += defaults.selected;
        if (defaults.selected.empty() || !defaults.warning.empty()) {
            if (!defaults.selected.empty()) label += "　";
            label += "自動選択（" + candidate + "）";
        }
        if (!defaults.warning.empty()) label += "　" + defaults.warning;
        defaultLabel->SetLabelText(Text(label));
        defaultLabel->SetToolTip(Text(label));
        ui::ShowState(defaultLabel, defaults.warning.empty() ? ui::State::Normal : ui::State::Warning);
        resetDefault->Enable(!defaults.selected.empty() || !defaults.warning.empty());
    }

    void Select(long index)
    {
        if (index < 0 || size_t(index) >= rows.size()) return;
        const auto& row = rows[index];
        selected = row.slot;
        selectedVersion = row.version;
        EnableActions(row.managed);
        if (engines) {
            const bool current = row.version == defaults.selected && !row.version.empty();
            setDefault->Enable(row.compatible && !current);
            uninstall->Enable(row.managed && !current);
        }
        auto text = Text(row.details);
        if (engines && !defaults.selected.empty() && defaults.selected == row.version)
            text += wxS("\n既定版を外すには、別の版を既定にするか「自動選択に戻す」を選んでください。");
        if (!row.managed) text += wxS("\nバックアップ・修復・アンインストールには管理情報が必要です。");
        details->ChangeValue(text);
    }

    packages::Path SelectedFolder() const
    {
        const auto index = list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
        return index >= 0 && size_t(index) < rows.size() ? rows[index].folder : packages::Path{};
    }

    void ContextMenu(wxContextMenuEvent& event)
    {
        const bool keyboard = event.GetPosition() == wxDefaultPosition;
        int flags = 0;
        const auto index = keyboard ? list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) :
            list->HitTest(list->ScreenToClient(event.GetPosition()), flags);
        list->SetFocus();
        wxMenu menu;
        wxRect bounds;
        if (index >= 0 && size_t(index) < rows.size()) {
            const auto state = wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED;
            list->SetItemState(index, state, state);
            Select(index);
            list->GetItemRect(index, bounds);
            manager::AddPopupFolder(menu, this, rows[index].folder);
            menu.AppendSeparator();
            if (!rows[index].managed) {
                manager::AddButton(menu, install);
                manager::AddButton(menu, updates);
                menu.AppendSeparator();
            }
            if (engines) {
                manager::AddButton(menu, setDefault);
                manager::AddButton(menu, resetDefault);
                menu.AppendSeparator();
            }
            manager::AddButton(menu, backup);
            manager::AddButton(menu, repair);
            menu.AppendSeparator();
            manager::AddButton(menu, uninstall);
        } else {
            manager::AddButton(menu, install);
            manager::AddButton(menu, updates);
            manager::AddButton(menu, restore);
        }
        list->PopupMenu(&menu, manager::PopupPosition(list, event, bounds));
    }

    void ChooseRoot()
    {
        wxDirDialog dialog(this, wxS("パッケージの導入先を選択（キャラクターの参照先は変わりません）"),
                           root->wstring(), wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
        if (dialog.ShowModal() != wxID_OK) return;
        *root = packages::Path(dialog.GetPath().ToStdWstring());
        Reload();
    }

    using Action = packages::Action;
    wxButton *install, *updates, *chooseRoot, *backup, *restore, *repair, *uninstall;

    void EnableActions(bool enabled)
    {
        if (setDefault) setDefault->Disable();
        backup->Enable(enabled);
        repair->Enable(enabled);
        uninstall->Enable(enabled);
    }

    bool ChooseSource(Action& action, std::string& slot, packages::Path& source)
    {
        if (action == Action::RepairZip) {
            const auto answer = nesora::dialogs::Message(this, wxS("パッケージの修復"),
                wxS("修復元を選んでください。"),
                wxS("導入時と同じ版の正常なデータを使います。変更済みのファイルは自動でバックアップします。"),
                wxS("個別 ZIP"), wxS("バックアップ"), wxICON_QUESTION);
            if (answer == wxID_NO) action = Action::RepairBackup;
            else if (answer != wxID_YES) return false;
        }
        if (action == Action::Install || action == Action::RepairZip) {
            wxFileDialog dialog(this, wxS("音諳ふるの個別 ZIP を選択"), {}, {},
                                wxS("個別 ZIP (*.zip)|*.zip"), wxFD_OPEN | wxFD_FILE_MUST_EXIST);
            if (dialog.ShowModal() != wxID_OK) return false;
            source = dialog.GetPath().ToStdWstring();
        }
        if (action == Action::Restore || action == Action::RepairBackup) {
            const bool restoring = action == Action::Restore;
            std::vector<packages::BackupInfo> entries;
            wxArrayString labels;
            {
                wxBusyCursor busy;
                for (const auto& entry : packages::History(*root)) {
                    if (!entry.slot.empty() && (entry.slot.rfind("engine/", 0) == 0) != engines) continue;
                    if (!restoring && (!entry.complete || entry.slot != slot ||
                        entry.version != selectedVersion)) continue;
                    entries.push_back(entry);
                    labels.Add(Text(entry.label));
                }
            }
            if (entries.empty()) {
                nesora::dialogs::Notice(this, wxS("バックアップ履歴"), restoring ? wxS("このタブのバックアップはまだありません。") :
                             wxS("同じ版の正常なバックアップがありません。個別 ZIP を選んでください。"));
                return false;
            }
            wxSingleChoiceDialog history(this, restoring ? wxS("復元するバックアップを選択してください。アンインストール済みのものも含みます。") :
                                         wxS("修復に使用するバックアップを選択してください。"), wxS("バックアップ履歴"), labels);
            history.SetMinSize(FromDIP(wxSize(650, 330)));
            history.Fit();
            if (history.ShowModal() != wxID_OK) return false;
            const auto& entry = entries.at(history.GetSelection());
            if (entry.slot.empty()) {
                nesora::feedback::Error(this, wxS("バックアップを使用できません"),
                    wxS("バックアップの管理情報が破損しています。"),
                    wxS("別のバックアップを選ぶか、同じ版の個別 ZIP で修復してください。"), Text(entry.label));
                return false;
            }
            source = entry.id;
            slot = entry.slot;
        }
        return true;
    }

    void Run(Action action)
    {
        packages::Path source;
        try {
            std::string slot = action == Action::Install ? "" : selected;
            if (!ChooseSource(action, slot, source)) return;
            std::unique_ptr<packages::Installation> operation;
            {
                wxBusyCursor busy;
                operation = std::make_unique<packages::Installation>(*root, action, slot, source);
            }
            const auto& item = operation->Preview();
            const auto title = Text(item.name + "　" + item.version);
            const bool manual = action == Action::Backup;
            wxString message = wxS("導入先　") + wxString(root->wstring()) + wxS("\n") + Text(item.details);
            if (action == Action::Install || action == Action::RepairZip)
                message += wxS("\n\n配布元は認証されません。信頼できる ZIP のみ選んでください。");
            if (action == Action::Restore || action == Action::RepairBackup)
                message += wxS("\n信頼できるバックアップのみ使用してください。");
            if (action == Action::Uninstall)
                message += wxS("\nキャラクターや追加したファイルは削除しません。");
            const bool restart = operation->RequiresRestart();
            if (!manual && !restart) message += wxS("\n対象のアプリを閉じてから実行してください。");
            const auto verb = restart ? wxS("更新して再起動") :
                              action == Action::Uninstall ? wxS("アンインストール") :
                              action == Action::Backup ? wxS("バックアップを作成") :
                              action == Action::Restore ? wxS("復元") :
                              action == Action::Install ? wxS("導入・更新") : wxS("修復");
            if (nesora::dialogs::Message(this, wxS("パッケージ操作の確認"), title + "\n" + Text(item.status),
                    message, verb, {}, wxCANCEL_DEFAULT | (manual ? wxICON_QUESTION : wxICON_WARNING)) != wxID_OK) return;
            {
                wxBusyCursor busy;
                if (restart) {
                    operation->StartSelfUpdate();
                    wxTheApp->GetTopWindow()->Close();
                    return;
                }
                operation->Apply();
            }
            const auto target = item.engine ? 2 : 1;
            auto* page = static_cast<PackagePage*>(book->GetPage(target));
            page->selected = item.slot;
            if (book->GetSelection() != target) book->SetSelection(target);
            else Reload();
            wxString result = title + wxS("\n") + Text(item.status);
            if (!operation->SavedBackup().empty())
                result += wxS("\n\nバックアップの保存先\n") + wxString(operation->SavedBackup().wstring());
            nesora::feedback::Info(page, title + wxS("　") + Text(item.status) + wxS("　完了"));
            nesora::dialogs::Notice(page, wxS("操作が完了しました"), result);
        } catch (const std::exception& e) {
            Reload();
            const auto title = action == Action::Install ? wxS("パッケージを導入できません") :
                               action == Action::Uninstall ? wxS("アンインストールできません") :
                               action == Action::Backup ? wxS("バックアップを作成できません") :
                               action == Action::Restore ? wxS("バックアップを復元できません") :
                               wxS("パッケージを修復できません");
            auto context = wxS("導入先　") + wxString(root->wstring());
            if (!source.empty()) context += "\n" + wxString(source.wstring());
            nesora::feedback::Error(this, title, Text(e.what()),
                wxS("対象のアプリを閉じ、導入先とパッケージの内容を確認してください。"), context);
        }
    }

public:
    PackagePage(wxNotebook* parent, std::shared_ptr<packages::Path> folder, bool engine)
        : wxScrolledWindow(parent), book(parent), root(folder), engines(engine)
    {
        ui::Page(this);
        const int tight = FromDIP(ui::tight), gap = FromDIP(ui::gap), inset = FromDIP(ui::inset);
        auto* layout = new wxBoxSizer(wxVERTICAL);
        auto button = [&](const wxString& label, void (PackagePage::*action)()) {
            auto* b = ui::Button(this, label);
            b->Bind(wxEVT_BUTTON, [this, action](wxCommandEvent&) { (this->*action)(); });
            return b;
        };
        auto operation = [&](const wxString& label, Action action) {
            auto* b = ui::Button(this, label);
            b->Bind(wxEVT_BUTTON, [this, action](wxCommandEvent&) { Run(action); });
            return b;
        };
        auto* header = ui::Header(this, engines ? wxS("音諳本体") : wxS("アプリケーションと辞書"));
        chooseRoot = button(wxS("導入先を変更…"), &PackagePage::ChooseRoot);
        header->Add(chooseRoot, 0, wxRIGHT, gap);
        header->Add(button(wxS("再読み込み"), &PackagePage::Reload));
        layout->Add(header, 0, wxEXPAND);
        location = ui::Label(this, {}, ui::Type::Note, wxST_ELLIPSIZE_MIDDLE);
        manager::BindFolderLabel(location, [this] { return *root; });
        layout->Add(location, 0, wxEXPAND | wxTOP, tight);

        auto* toolbar = new wxBoxSizer(wxHORIZONTAL);
        install = operation(wxS("ZIPから導入・更新…"), Action::Install);
        updates = button(wxS("更新を確認…"), &PackagePage::CheckUpdates);
        toolbar->Add(install, 0, wxRIGHT, gap);
        toolbar->Add(updates);
        if (engines) {
            toolbar->AddStretchSpacer();
            setDefault = button(wxS("既定に設定…"), &PackagePage::UseSelected);
            resetDefault = button(wxS("自動選択に戻す…"), &PackagePage::UseAutomatic);
            toolbar->Add(setDefault, 0, wxRIGHT, gap);
            toolbar->Add(resetDefault);
        }
        layout->Add(toolbar, 0, wxEXPAND | wxTOP, inset);
        list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
        list->SetName(engines ? wxS("本体一覧") : wxS("アプリケーションと辞書"));
        list->SetMinSize(FromDIP(wxSize(320, 96)));
        ui::Paint(list, ui::Surface::Content);
        list->AppendColumn(wxS("名前"), wxLIST_FORMAT_LEFT, FromDIP(235));
        list->AppendColumn(wxS("バージョン"), wxLIST_FORMAT_LEFT, FromDIP(145));
        list->AppendColumn(wxS("状態"), wxLIST_FORMAT_LEFT, FromDIP(170));
        ui::FillLastColumn(list, 170);
        list->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent&) { EnableActions(false); });
        list->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent& e) { Select(e.GetIndex()); });
        list->Bind(wxEVT_CONTEXT_MENU, &PackagePage::ContextMenu, this);
        layout->Add(list, 2, wxEXPAND | wxTOP, gap);

        auto* actions = new wxBoxSizer(wxHORIZONTAL);
        backup = operation(wxS("バックアップ…"), Action::Backup);
        restore = operation(wxS("履歴から復元…"), Action::Restore);
        repair = operation(wxS("修復…"), Action::RepairZip);
        uninstall = operation(wxS("アンインストール…"), Action::Uninstall);
        actions->Add(backup, 0, wxRIGHT, gap);
        actions->Add(restore, 0, wxRIGHT, gap);
        actions->Add(repair);
        actions->AddStretchSpacer();
        actions->Add(uninstall);
        EnableActions(false);
        layout->Add(actions, 0, wxEXPAND | wxTOP, gap);
        if (engines) {
            defaultLabel = ui::Label(this, {}, ui::Type::Section, wxST_ELLIPSIZE_END);
            layout->Add(defaultLabel, 0, wxEXPAND | wxTOP, inset);
            layout->Add(ui::Label(this, wxS("試聴の優先順　声の推奨版 → 既定版 → 互換性のある最新版"),
                                  ui::Type::Note), 0, wxTOP, tight);
        } else {
            layout->Add(ui::Label(this, wxS("選択したパッケージの詳細"), ui::Type::Section), 0, wxTOP, inset);
        }
        details = new wxTextCtrl(this, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
        details->SetMinSize(FromDIP(wxSize(160, 52)));
        ui::Paint(details, ui::Surface::Content);
        layout->Add(details, 1, wxEXPAND | wxTOP, tight);
        nesora::Scrollable(this, ui::Padded(this, layout), wxSize(584, 390));
    }

    void AddCommands(wxMenu* menu, PackagePage* enginePage)
    {
        auto command = [this, menu, enginePage](wxButton* PackagePage::*field, bool needsPage = false) {
            auto target = [this, enginePage, field]() {
                auto* page = enginePage->IsShown() ? enginePage : this;
                return page->*field;
            };
            auto* button = this->*field;
            if (!button) button = enginePage->*field;
            const int id = menu->Append(wxID_ANY, button->GetLabel())->GetId();
            wxGetTopLevelParent(this)->Bind(wxEVT_UPDATE_UI, [this, target, needsPage, enginePage](wxUpdateUIEvent& e) {
                auto* current = target();
                e.Enable(current && current->IsEnabled() &&
                         (!needsPage || IsShown() || enginePage->IsShown()));
            }, id);
            menu->Bind(wxEVT_MENU, [this, target, needsPage, enginePage](wxCommandEvent&) {
                if (!IsShown() && !enginePage->IsShown()) {
                    if (needsPage) return;
                    book->SetSelection(book->FindPage(this));
                }
                auto* current = target();
                manager::Click(current);
            }, id);
        };
        command(&PackagePage::install);
        command(&PackagePage::updates);
        command(&PackagePage::chooseRoot);
        manager::AddFolderCommands(*menu, book, wxS("導入先フォルダー"), [this] { return *root; });
        manager::AddFolderCommands(*menu, book, wxS("選択したパッケージのフォルダー"), [this, enginePage] {
            if (enginePage->IsShown()) return enginePage->SelectedFolder();
            return IsShown() ? SelectedFolder() : packages::Path{};
        });
        manager::AddFolderCommands(*menu, book, wxS("バックアップフォルダー"), [this] {
            return *root / ".package-backups";
        }, false);
        menu->AppendSeparator();
        command(&PackagePage::backup, true);
        command(&PackagePage::restore);
        command(&PackagePage::repair, true);
        command(&PackagePage::uninstall, true);
        menu->AppendSeparator();
        command(&PackagePage::setDefault, true);
        command(&PackagePage::resetDefault, true);
    }

    void Reload()
    {
        location->SetLabelText(wxS("導入先　") + wxString(root->wstring()));
        location->SetToolTip(root->wstring());
        EnableActions(false);
        if (engines) {
            resetDefault->Disable();
            defaultLabel->SetLabelText({});
        }
        list->DeleteAllItems();
        rows.clear();
        details->Clear();
        try {
            wxBusyCursor busy;
            long current = 0;
            const auto items = packages::Scan(*root, engines ? &defaults : nullptr);
            if (engines) ShowDefault();
            for (const auto& row : items) {
                if (row.engine != engines) continue;
                const auto i = list->InsertItem(list->GetItemCount(), Text(row.name));
                list->SetItem(i, 1, row.version.empty() ? wxS("—") : Text(row.version));
                const bool currentDefault = engines && !defaults.selected.empty() && defaults.selected == row.version;
                list->SetItem(i, 2, Text(currentDefault ? "既定 ・ " + row.status : row.status));
                if (currentDefault) list->SetItemFont(i, ui::Font(ui::Type::Section));
                if (row.status == "ファイル不足" || row.status == "管理情報エラー")
                    list->SetItemTextColour(i, ui::StateColour(ui::State::Error));
                else if (row.status == "変更あり" || row.status == "未管理")
                    list->SetItemTextColour(i, ui::StateColour(ui::State::Warning));
                if (row.slot == selected) current = i;
                rows.push_back(row);
            }
            const wxString group = engines ? wxS("本体") : wxS("アプリケーション・辞書");
            nesora::feedback::Context(this, group + wxString::Format(wxS("　%zu 件"), rows.size()));
            if (rows.empty()) {
                nesora::feedback::Info(this, group + wxS("がありません。個別 ZIP から導入できます。"));
                return;
            }
            list->SetItemState(current, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                               wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
            list->EnsureVisible(current);
            Select(current);
            nesora::feedback::Info(this, group + wxS("の一覧を読み込みました。"));
        } catch (const std::exception& e) {
            const auto problem = nesora::feedback::Explain(wxS("導入先を確認できません"), Text(e.what()),
                wxS("導入先と読み取り権限を確認し、再読み込みしてください。"), wxString(root->wstring()));
            nesora::feedback::Context(this, engines ? wxS("本体") : wxS("アプリケーション・辞書"));
            nesora::feedback::Info(this, problem.Summary());
            details->ChangeValue(problem.reason + "\n" + problem.action + "\n\n" + problem.details);
        }
    }
};
} // namespace

void AddPackagePages(wxNotebook* tabs, wxFrame* frame, wxMenuBar* menus)
{
    auto root = std::make_shared<packages::Path>(GetInstallationRoot().ToStdWstring());
    auto* apps = new PackagePage(tabs, root, false);
    auto* engines = new PackagePage(tabs, root, true);
    tabs->AddPage(apps, wxS("アプリケーション"));
    tabs->AddPage(engines, wxS("本体"));
    auto* menu = new wxMenu;
    for (auto* page : {apps, engines}) {
        const auto index = tabs->FindPage(page);
        const int id = menu->Append(wxID_ANY, tabs->GetPageText(index) + wxS("一覧を表示"))->GetId();
        menu->Bind(wxEVT_MENU, [tabs, index](wxCommandEvent&) { tabs->SetSelection(index); }, id);
    }
    menu->AppendSeparator();
    apps->AddCommands(menu, engines);
    menus->Append(menu, wxS("アプリケーション(&A)"));
    frame->Bind(wxEVT_MENU, [tabs, apps, engines](wxCommandEvent& e) {
        if (tabs->GetCurrentPage() == apps) apps->Reload();
        else if (tabs->GetCurrentPage() == engines) engines->Reload();
        else e.Skip();
    }, wxID_REFRESH);
    tabs->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED,
        [frame, apps, engines, message = wxString(), counts = wxString()](wxBookCtrlEvent& event) mutable {
        auto* bar = frame->GetStatusBar();
        if (event.GetOldSelection() == 0) {
            message = bar->GetStatusText(0);
            counts = bar->GetStatusText(1);
        }
        if (event.GetSelection() == 0) {
            nesora::feedback::Context(frame, counts);
            nesora::feedback::Info(frame, message);
        } else (event.GetSelection() == 1 ? apps : engines)->Reload();
        event.Skip();
    });
}
