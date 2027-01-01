// SPDX-License-Identifier: MIT
#include "Diagnostics.h"
#include "InstallationLocation.h"
#include "ManagerMenus.h"
#include <NesoraTheme.h>
#include <NesoraUserDirectory.h>
#include <wx/listctrl.h>
#include <chrono>
#include <future>
#include <VersionHelpers.h>

namespace {
namespace ui = nesora::theme;
using namespace diagnostics;

wxString SystemDescription()
{
    // Avoid arbitrary registry strings and machine names in the shared text.
    int major = 0, minor = 0, build = 0;
    wxGetOsVersion(&major, &minor, &build);
    wxString name = wxS("Windows");
    if (IsWindowsServer()) name += wxS(" Server");
    else if (major == 10) name += build >= 22000 ? wxS(" 11") : wxS(" 10");
    else if (major) name += wxString::Format(" %d.%d", major, minor);
    SYSTEM_INFO system{};
    GetNativeSystemInfo(&system);
    if (system.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64) name += " x64";
    if (system.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64) name += " ARM64";
    if (build) name += wxString::Format(wxS("（ビルド %d）"), build);
    return name;
}

class DiagnosticsDialog final : public wxDialog {
    const Path root, browser, preferences;
    wxStaticText* summary;
    wxListCtrl* list;
    wxTextCtrl* details;
    wxButton* retry;
    wxTimer timer;
    std::future<Report> scan;
    Report rows;
    bool closing = false;

    void Start()
    {
        retry->Disable();
        list->DeleteAllItems();
        rows.clear();
        details->ChangeValue(wxS("ファイルの構成・形式とフォルダーの権限を確認しています。"));
        summary->SetLabelText(wxS("診断中…"));
        ui::ShowState(summary, ui::State::Active);
        try {
            scan = std::async(std::launch::async, diagnostics::Inspect, root, browser, preferences);
            timer.Start(80);
        } catch (const std::exception& error) {
            Failed(error);
        }
    }

    void Failed(const std::exception& error)
    {
        summary->SetLabelText(wxS("診断を完了できませんでした。"));
        ui::ShowState(summary, ui::State::Error);
        details->ChangeValue(wxString::FromUTF8(error.what()));
        retry->Enable();
    }

    void Poll()
    {
        if (!scan.valid() || scan.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        timer.Stop();
        if (closing) {
            wxDialog::EndModal(wxID_CANCEL);
            return;
        }
        try {
            rows = scan.get();
        } catch (const std::exception& error) {
            Failed(error);
            return;
        }
        long first = 0;
        int warnings = 0;
        for (const auto& row : rows) {
            const long i = list->InsertItem(list->GetItemCount(), wxString::FromUTF8(row.name));
            const bool problem = row.state == State::Warning;
            const bool info = row.state == State::Info;
            list->SetItem(i, 1, problem ? wxS("要確認") : info ? wxS("参考") : wxS("正常"));
            list->SetItem(i, 2, wxString::FromUTF8(row.summary));
            if (problem) {
                list->SetItemTextColour(i, ui::StateColour(ui::State::Warning));
                if (warnings++ == 0) first = i;
            }
        }
        summary->SetLabelText(warnings ? wxString::Format(wxS("要確認の項目が %d 件あります。"), warnings) :
                                         wxString(wxS("診断した項目に問題は見つかりませんでした。")));
        ui::ShowState(summary, warnings ? ui::State::Warning : ui::State::Success);
        const auto selected = wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED;
        list->SetItemState(first, selected, selected);
        list->EnsureVisible(first);
        retry->Enable();
        list->SetFocus();
    }

    void EndModal(int code) override
    {
        if (scan.valid()) {
            closing = true;
            summary->SetLabelText(wxS("診断が終わり次第、閉じます。"));
            return;
        }
        wxDialog::EndModal(code);
    }

public:
    DiagnosticsDialog(wxWindow* parent, const wxString& characters)
        : wxDialog(parent, wxID_ANY, wxS("インストール環境の診断"), wxDefaultPosition, wxDefaultSize,
                   wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
          root(GetInstallationRoot().ToStdWstring()), browser(characters.ToStdWstring()),
          preferences(nesora::UserDirectory()), timer(this)
    {
        ui::Page(this);
        const int gap = FromDIP(ui::gap);
        auto* layout = new wxBoxSizer(wxVERTICAL);
        summary = ui::Label(this, {}, ui::Type::Section);
        layout->Add(summary, 0, wxEXPAND);
        auto path = [&](const wxString& label, const Path& folder) {
            auto* line = ui::Label(this, label + wxString(folder.wstring()), ui::Type::Note, wxST_ELLIPSIZE_MIDDLE);
            line->SetToolTip(folder.wstring());
            layout->Add(line, 0, wxEXPAND | wxTOP, FromDIP(ui::tight));
        };
        path(wxS("実行中のマネージャーの場所　"), root);
        if (browser != root) path(wxS("キャラクターの参照先　"), browser);
        list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
        list->SetName(wxS("診断結果"));
        list->AppendColumn(wxS("診断項目"), wxLIST_FORMAT_LEFT, FromDIP(216));
        list->AppendColumn(wxS("状態"), wxLIST_FORMAT_LEFT, FromDIP(85));
        list->AppendColumn(wxS("結果"), wxLIST_FORMAT_LEFT, FromDIP(300));
        ui::FillLastColumn(list, 265);
        ui::Paint(list, ui::Surface::Content);
        layout->Add(list, 3, wxEXPAND | wxTOP, gap);
        details = new wxTextCtrl(this, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
        details->SetName(wxS("診断の詳細"));
        ui::Paint(details, ui::Surface::Content);
        layout->Add(details, 2, wxEXPAND | wxTOP, gap);
        list->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent& event) {
            details->ChangeValue(wxString::FromUTF8(rows.at(event.GetIndex()).details));
        });
        auto* buttons = new wxBoxSizer(wxHORIZONTAL);
        buttons->Add(ui::Label(this, wxS("ファイルの変更や音声合成は行いません。"), ui::Type::Note),
                     0, wxALIGN_CENTER_VERTICAL);
        buttons->AddStretchSpacer();
        retry = ui::Button(this, wxS("再診断"));
        retry->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Start(); });
        buttons->Add(retry, 0, wxRIGHT, gap);
        buttons->Add(ui::Button(this, wxS("閉じる"), wxID_CANCEL));
        layout->Add(buttons, 0, wxEXPAND | wxTOP, FromDIP(ui::inset));
        SetSizer(ui::Padded(this, layout));
        SetMinClientSize(FromDIP(wxSize(620, 390)));
        SetClientSize(FromDIP(wxSize(710, 515)));
        CentreOnParent();
        Bind(wxEVT_TIMER, [this](wxTimerEvent&) { Poll(); });
        Start();
    }
};
} // namespace

void ShowDiagnostics(wxWindow* parent, const wxString& characters)
{
    DiagnosticsDialog dialog(parent, characters);
    dialog.ShowModal();
}

void ShowEnvironmentInfo(wxWindow* parent, const wxString& characters)
{
    wxDialog dialog(parent, wxID_ANY, wxS("環境情報"), wxDefaultPosition, wxDefaultSize,
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    ui::Page(&dialog);
    const int gap = dialog.FromDIP(ui::gap);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(ui::Header(&dialog, wxS("不具合報告用の環境情報")), 0, wxEXPAND);
    layout->Add(ui::Label(&dialog, wxS("下の内容だけをコピーします。自動送信は行いません。\n画面写真を添えるときは、名前・パス・試聴文の写り込みにご注意ください。"),
                          ui::Type::Note), 0, wxTOP, gap);
    auto* counts = new wxCheckBox(&dialog, wxID_ANY, wxS("キャラクター・話し方などの件数を含める"));
    layout->Add(counts, 0, wxTOP, gap);
    auto* text = new wxTextCtrl(&dialog, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize,
                                wxTE_MULTILINE | wxTE_READONLY);
    text->SetName(wxS("コピーする環境情報"));
    ui::Paint(text, ui::Surface::Content);
    layout->Add(text, 1, wxEXPAND | wxTOP | wxBOTTOM, dialog.FromDIP(ui::inset));
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* status = ui::Label(&dialog, wxS("環境情報を取得しています…"), ui::Type::Note, wxST_ELLIPSIZE_END);
    buttons->Add(status, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    auto* copy = ui::Button(&dialog, wxS("全文をコピー"));
    copy->Disable();
    buttons->Add(copy, 0, wxRIGHT, gap);
    buttons->Add(ui::Button(&dialog, wxS("閉じる"), wxID_CANCEL));
    layout->Add(buttons, 0, wxEXPAND);
    dialog.SetSizer(ui::Padded(&dialog, layout));
    dialog.SetMinClientSize(dialog.FromDIP(wxSize(520, 390)));
    dialog.SetClientSize(dialog.FromDIP(wxSize(570, 455)));
    dialog.CentreOnParent();

    wxString report;
    copy->Bind(wxEVT_BUTTON, [&, status](wxCommandEvent&) {
        const bool ok = !report.empty() && manager::CopyText(report);
        status->SetLabelText(ok ? wxS("環境情報をコピーしました。") : wxS("コピーできません。もう一度お試しください。"));
        ui::ShowState(status, ok ? ui::State::Success : ui::State::Error);
    });
    auto failed = [status, counts] {
        counts->Enable();
        status->SetLabelText(wxS("取得できません。画面を開き直してください。"));
        ui::ShowState(status, ui::State::Error);
    };
    std::future<std::string> task;
    wxTimer timer(&dialog);
    dialog.Bind(wxEVT_TIMER, [&](wxTimerEvent&) {
        if (!task.valid() || task.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        timer.Stop();
        try {
            report = wxS("音諳零号機四型 環境情報\nOS　") + SystemDescription() + "\n\n" +
                     wxString::FromUTF8(task.get());
            text->ChangeValue(report);
            counts->Enable();
            status->SetLabelText(wxS("ユーザー名・パス・試聴文は含みません。"));
            copy->Enable();
        } catch (const std::exception&) {
            failed();
        }
    });
    auto refresh = [&] {
        counts->Disable();
        copy->Disable();
        report.clear();
        text->Clear();
        status->SetLabelText(wxS("環境情報を取得しています…"));
        try {
            task = std::async(std::launch::async, diagnostics::EnvironmentInfo,
                              Path(GetInstallationRoot().ToStdWstring()),
                              counts->IsChecked() ? Path(characters.ToStdWstring()) : Path{});
            timer.Start(80);
        } catch (const std::exception&) { failed(); }
    };
    counts->Bind(wxEVT_CHECKBOX, [&](wxCommandEvent&) { refresh(); });
    refresh();
    dialog.ShowModal();
}
