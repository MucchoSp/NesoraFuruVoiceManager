#include <NesoraTheme.h>
#include <NesoraFeedback.h>
#include <NesoraDialogs.h>
#include "Updates.h"
#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/stdpaths.h>
#include <wx/dirdlg.h>
#include <wx/gauge.h>
#include <future>
#include <chrono>

namespace {
namespace updates = packages::updates;
namespace ui = nesora::theme;
wxString Text(const std::string& value) { return wxString::FromUTF8(value); }

class UpdateDialog final : public wxDialog {
    packages::Path root;
    wxTimer timer;
    wxStaticText* summary;
    wxListCtrl* list;
    wxTextCtrl* details;
    wxButton *open, *retry, *close;
    std::vector<updates::Result> rows;
    updates::Progress progress;
    std::future<std::vector<updates::Result>> task;

    std::future<std::unique_ptr<packages::Installation>> download;
    wxButton *install, *save;
    wxGauge* gauge;
    long selected = -1;
    packages::Path saveFolder;

    void Summary(const wxString& text, ui::State state = ui::State::Active)
    {
        summary->SetLabelText(text);
        ui::ShowState(summary, state);
    }

    bool RunningManager(const updates::Result& row) const
    {
        if (row.local.slot != "manager") return false;
        std::error_code ec;
        return std::filesystem::equivalent(root / "NesoraVoiceManager.exe",
            packages::Path(wxStandardPaths::Get().GetExecutablePath().ToStdWstring()), ec);
    }

    void DisableSelection()
    {
        open->Disable();
        save->Disable();
        install->Disable();
    }

    void StartDownload(bool saveOnly)
    {
        if (selected < 0 || size_t(selected) >= rows.size() || download.valid() || task.valid()) return;
        const auto& row = rows[selected];
        saveFolder.clear();
        if (saveOnly) {
            wxDirDialog folder(this, wxS("ZIP と照合ファイルの保存先を選択"));
            if (folder.ShowModal() != wxID_OK) return;
            saveFolder = folder.GetPath().ToStdWstring();
        }
        progress.received = 0;
        progress.cancel = false;
        progress.verifying = false;
        try {
            download = std::async(std::launch::async, [folder = root, dest = saveFolder, row, &state = progress] {
                return updates::Download(folder, row, state, dest);
            });
        } catch (const std::exception& e) {
            Summary(wxS("ダウンロードを開始できませんでした。"), ui::State::Error);
            nesora::feedback::Error(this, wxS("ダウンロードを開始できません"), Text(e.what()),
                wxS("しばらく待ってから、もう一度ダウンロードしてください。"), Text(row.archive));
            return;
        }
        retry->Disable();
        DisableSelection();
        list->Disable();
        close->SetLabel(wxS("中止"));
        gauge->SetValue(0);
        Summary(wxS("ダウンロードを開始しています…"));
        timer.Start(100);
    }

    void FinishDownload()
    {
        Finish();
        list->Enable();
        close->Enable();
        Select(selected);
        gauge->SetValue(0);
        try {
            auto operation = download.get();
            if (!operation) {
                gauge->SetValue(100);
                Summary(wxS("ZIP と照合ファイルを保存しました。"), ui::State::Success);
                details->AppendText(wxS("\n保存先　") + wxString(saveFolder.wstring()));
                return;
            }
            if (progress.cancel) {
                Summary(wxS("導入を中止しました。"), ui::State::Normal);
                return;
            }
            gauge->SetValue(100);
            Summary(wxS("ダウンロードと検証が完了しました。"), ui::State::Success);
            const auto& item = operation->Preview();
            const bool restart = operation->RequiresRestart();
            const auto detail = wxS("導入先　") + wxString(root.wstring()) + wxS("\n") +
                Text(item.details + "\n" + rows[selected].archive) +
                (restart ? wxS("") : wxS("\n\n対象のアプリを閉じてから実行してください。"));
            const auto action = restart ? wxS("更新して再起動") :
                rows[selected].status == updates::Status::Newer ? wxS("更新") : wxS("導入");
            if (nesora::dialogs::Message(this, wxS("オンライン導入の確認"),
                    Text(item.name + "　" + item.version + "\n" + item.status), detail, action, {},
                    wxICON_WARNING | wxCANCEL_DEFAULT) != wxID_OK) {
                Summary(wxS("キャンセルしました。導入先は変更していません。"), ui::State::Normal);
                return;
            }
            {
                wxBusyCursor busy;
                if (restart) {
                    operation->StartSelfUpdate();
                    EndModal(wxID_APPLY);
                    return;
                }
                operation->Apply();
            }
            wxString result = Text(item.name + "　" + item.version + "\n" + item.status);
            if (!operation->SavedBackup().empty())
                result += wxS("\n\nバックアップの保存先\n") + wxString(operation->SavedBackup().wstring());
            nesora::dialogs::Notice(this, wxS("操作が完了しました"), result);
            Start();
        } catch (const std::exception& e) {
            if (progress.cancel) {
                Summary(wxS("ダウンロードを中止しました。"), ui::State::Normal);
                return;
            }
            Summary(wxS("操作に失敗しました。"), ui::State::Error);
            nesora::feedback::Error(this, saveFolder.empty() ? wxS("オンライン導入を完了できません") :
                wxS("ZIP を保存できません"), Text(e.what()),
                wxS("通信状態と保存先を確認し、もう一度更新を確認してください。"),
                Text(rows[selected].archive) + "\n" + wxString((saveFolder.empty() ? root : saveFolder).wstring()));
        }
    }

    void PollDownload()
    {
        if (download.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            FinishDownload();
            return;
        }
        if (progress.cancel) return;
        const auto& row = rows[selected];
        const auto total = row.zip.size + row.checksum.size;
        const auto received = progress.received.load();
        const int percent = static_cast<int>(100 * received / total);
        gauge->SetValue(percent);
        if (progress.verifying) {
            Summary(wxS("SHA-256 とパッケージの内容を検証しています…"));
        } else {
            Summary(wxString::Format(wxS("ダウンロード中　%d%%　%.2f / %.2f MB"),
                                                    percent, received / 1000000., total / 1000000.));
        }
    }

    void Start()
    {
        progress.cancel = false;
        progress.finished = 0;
        retry->Disable();
        DisableSelection();
        selected = -1;
        gauge->SetValue(0);
        close->SetLabel(wxS("中止"));
        rows.clear();
        list->DeleteAllItems();
        Summary(wxS("GitHub Releases を確認しています…"));
        details->ChangeValue(wxS("正式リリースの個別 ZIP を確認します。キャラクターは対象外です。\n"
                                 "導入先や手元のバージョンは送信しません。"));
        try {
            task = std::async(std::launch::async, [folder = root, &state = progress] {
                return updates::Check(folder, state);
            });
            timer.Start(100);
        } catch (const std::exception& e) {
            Summary(wxS("更新確認を開始できませんでした。"), ui::State::Error);
            Finish();
            nesora::feedback::Error(this, wxS("更新確認を開始できません"), Text(e.what()),
                wxS("しばらく待ってから、もう一度更新を確認してください。"), wxString(root.wstring()));
        }
    }

    void Finish()
    {
        timer.Stop();
        retry->Enable();
        close->SetLabel(wxS("閉じる"));
    }

    void Poll()
    {
        if (download.valid()) {
            PollDownload();
            return;
        }
        if (!task.valid()) return;
        if (task.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            if (!progress.cancel)
                Summary(wxString::Format(wxS("GitHub Releases を確認しています…　%u / 4"),
                                                       progress.finished.load()));
            return;
        }
        Finish();
        try {
            rows = task.get();
        } catch (const std::exception& e) {
            const auto problem = nesora::feedback::Explain(wxS("更新を確認できません"), Text(e.what()),
                wxS("導入先とファイルの読み取り権限を確認してください。"), wxString(root.wstring()));
            Summary(problem.title, ui::State::Error);
            details->ChangeValue(problem.reason + "\n" + problem.action + "\n\n" + problem.details);
        }
        if (progress.cancel) {
            wxDialog::EndModal(wxID_CANCEL);
            return;
        }
        if (rows.empty()) return;
        int newer = 0, available = 0, failed = 0;
        long first = 0;
        for (const auto& row : rows) {
            const auto i = list->InsertItem(list->GetItemCount(), Text(row.local.name));
            const auto& local = row.local;
            list->SetItem(i, 1, Text(local.version.empty() ? local.status : local.version));
            list->SetItem(i, 2, row.version.empty() ? wxString(wxS("—")) : Text(row.version));
            list->SetItem(i, 3, Text(row.Label()));
            if (row.status == updates::Status::Newer) {
                if (!newer) first = i;
                ++newer;
                list->SetItemFont(i, list->GetFont().Bold());
            }
            if (row.status == updates::Status::Available) ++available;
            if (row.status == updates::Status::Failed) {
                ++failed;
                list->SetItemTextColour(i, ui::StateColour(ui::State::Error));
            } else if (row.status == updates::Status::Newer || row.status == updates::Status::Available) {
                list->SetItemTextColour(i, ui::StateColour(ui::State::Active));
            }
        }
        Summary(wxString::Format(wxS("更新・新版 %d 件　新規導入 %d 件　確認失敗 %d 件　"),
                                               newer, available, failed) + wxDateTime::Now().FormatISOTime(),
                failed ? ui::State::Warning : ui::State::Success);
        list->SetItemState(first, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                           wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
        list->EnsureVisible(first);
        Select(first);
    }

    void Select(long i)
    {
        if (i < 0 || static_cast<size_t>(i) >= rows.size()) return;
        selected = i;
        const auto& row = rows[i];
        wxString info = Text(row.details + "\n" + row.page);
        if (row.Downloadable()) {
            info += wxString::Format(wxS("\nZIP　%.2f MB"), row.zip.size / 1000000.);
            if (RunningManager(row))
                info += row.local.managed ? wxS("　自己更新時は自動で再起動します。") :
                    wxS("　未管理のファイルは上書きできません。");
        } else if (!row.archive.empty()) {
            info += wxS("\nZIP と照合ファイルの配布情報が揃っていないため取得できません。");
        }
        details->ChangeValue(info);
        save->Enable(row.Downloadable());
        install->Enable(row.Installable());
        open->Enable(!row.page.empty());
    }

    void EndModal(int code) override
    {
        if (task.valid() || download.valid()) {
            progress.cancel = true;
            Summary(wxS("中止しています。現在の通信が終わるまでお待ちください。"));
            close->Disable();
            return;
        }
        wxDialog::EndModal(code);
    }

public:
    UpdateDialog(wxWindow* parent, const packages::Path& folder)
        : wxDialog(parent, wxID_ANY, wxS("オンライン更新確認"), wxDefaultPosition, wxDefaultSize,
                   wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER), root(folder), timer(this)
    {
        ui::Page(this);
        const int gap = FromDIP(ui::gap), inset = FromDIP(ui::inset);
        auto* layout = new wxBoxSizer(wxVERTICAL);
        summary = ui::Label(this, wxS("更新を確認しています…"), ui::Type::Section);
        layout->Add(summary, 0, wxEXPAND);
        auto* path = ui::Label(this, wxS("導入先　") + wxString(root.wstring()), ui::Type::Note, wxST_ELLIPSIZE_MIDDLE);
        path->SetToolTip(root.wstring());
        layout->Add(path, 0, wxTOP | wxEXPAND, FromDIP(ui::tight));
        list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
        list->SetName(wxS("更新確認結果"));
        list->AppendColumn(wxS("パッケージ"), wxLIST_FORMAT_LEFT, FromDIP(205));
        list->AppendColumn(wxS("導入版"), wxLIST_FORMAT_LEFT, FromDIP(130));
        list->AppendColumn(wxS("公開版"), wxLIST_FORMAT_LEFT, FromDIP(130));
        list->AppendColumn(wxS("確認結果"), wxLIST_FORMAT_LEFT, FromDIP(165));
        list->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent& e) { Select(e.GetIndex()); });
        list->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent&) { DisableSelection(); });
        ui::Paint(list, ui::Surface::Content);
        ui::FillLastColumn(list, 165);
        layout->Add(list, 3, wxEXPAND | wxTOP, inset);
        details = new wxTextCtrl(this, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
        ui::Paint(details, ui::Surface::Content);
        layout->Add(details, 2, wxEXPAND | wxTOP, gap);
        gauge = new wxGauge(this, wxID_ANY, 100, wxDefaultPosition, FromDIP(wxSize(-1, 8)));
        layout->Add(gauge, 0, wxEXPAND | wxTOP | wxBOTTOM, inset);
        layout->Add(ui::Label(this, wxS("「導入・更新」ではダウンロードと検証の後に、変更内容を確認できます。"),
                              ui::Type::Note), 0, wxBOTTOM, inset);
        auto* buttons = new wxBoxSizer(wxHORIZONTAL);
        retry = ui::Button(this, wxS("再確認"));
        open = ui::Button(this, wxS("公開ページを開く…"));
        save = ui::Button(this, wxS("ZIPを保存…"));
        install = ui::Button(this, wxS("導入・更新…"));
        save->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { StartDownload(true); });
        install->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { StartDownload(false); });
        close = ui::Button(this, wxS("閉じる"), wxID_CANCEL);
        retry->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Start(); });
        open->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            const auto i = list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
            if (i >= 0 && static_cast<size_t>(i) < rows.size() && !wxLaunchDefaultBrowser(Text(rows[i].page)))
                nesora::feedback::Error(this, wxS("ページを開けません"), wxS("ブラウザーを起動できませんでした。"),
                        wxS("詳細の URL をコピーしてブラウザーで開いてください。"), Text(rows[i].page));
        });
        buttons->Add(retry);
        buttons->AddStretchSpacer();
        buttons->Add(open, 0, wxRIGHT, gap);
        buttons->Add(save, 0, wxRIGHT, gap);
        buttons->Add(install, 0, wxRIGHT, gap);
        buttons->Add(close);
        layout->Add(buttons, 0, wxEXPAND);
        SetSizer(ui::Padded(this, layout));
        SetMinClientSize(FromDIP(wxSize(695, 410)));
        SetClientSize(FromDIP(wxSize(755, 545)));
        CentreOnParent();
        Bind(wxEVT_TIMER, [this](wxTimerEvent&) { Poll(); });
        Start();
    }
};
}

bool ShowUpdates(wxWindow* parent, const packages::Path& root)
{
    UpdateDialog dialog(parent, root);
    return dialog.ShowModal() == wxID_APPLY;
}
