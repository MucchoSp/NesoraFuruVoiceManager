// SPDX-License-Identifier: MIT
#include "NesoraVoiceManager.h"
#include "ManagerMenus.h"
#include <NesoraLicenseViewer.h>
#include <wx/uri.h>

namespace fs = std::filesystem;
namespace ui = nesora::theme;
namespace feedback = nesora::feedback;

namespace {
using Info = nesora::license::Info;
wxString Text(const std::string& value) { return wxString::FromUTF8(value); }

// Only inspect the selected character and its own style directory. Resolve links
// before reading a document or handing a directory to the desktop.
bool LocalFolder(const fs::path& character, const fs::path& folder)
{
    std::error_code ec;
    const auto root = fs::canonical(character.parent_path(), ec);
    if (ec || !fs::is_directory(folder, ec)) return false;
    const auto actual = fs::canonical(folder, ec);
    return !ec && actual == root / folder.lexically_relative(character.parent_path());
}

bool Valid(const Info& info)
{
    try {
        nesora::license::Validate(info);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

struct Page {
    wxString source, body;
    ui::State state = ui::State::Normal;
    bool readable = false;
};

Page LoadPage(const fs::path& character, const fs::path& folder, const Info& info, bool style, bool online)
{
    if (!Valid({{}, {}, info.file, {}}))
        return {wxS("規約ファイル名が不正です。"), wxS("規約は JSON と同じフォルダー内の文書を指定してください。"), ui::State::Error};

    std::error_code ec;
    auto file = info.file;
    const bool declared = !file.empty();
    const bool configured = !info.name.empty() || !info.version.empty() || !info.url.empty();
    if (!declared && !configured && !(style && folder == character) && LocalFolder(character, folder)) {
        // Legacy packages may only have a README. Never substitute it for a declared document.
        for (const auto* name : {"TERMS-OF-USE.txt", "README.txt", "README.md", "README",
                                "LICENSE.txt", "LICENSE.md", "LICENSE", "COPYING.txt", "COPYING.md", "COPYING"}) {
            if (fs::is_regular_file(fs::symlink_status(folder / name, ec))) {
                file = name;
                break;
            }
        }
    }
    if (file.empty()) {
        wxString message;
        if (online) message = wxS("「規約のページを開く」から掲載先を確認してください。");
        else if (style) message = wxS("上の一覧からキャラクターの共通規約を確認してください。");
        else message = wxS("同梱の説明書や配布元の案内で利用条件を確認してください。");
        return {configured ? wxS("規約ファイルは指定されていません。") :
                style ? wxS("この話し方の個別規約は未設定です。") : wxS("キャラクターの共通規約は未設定です。"),
                message, online ? ui::State::Normal : ui::State::Warning};
    }

    const auto path = folder / fs::u8path(file);
    const auto label = Text(path.u8string());
    if (!LocalFolder(character, folder) || fs::is_symlink(path, ec))
        return {label, wxS("リンク先や選択範囲外の規約ファイルは表示できません。"), ui::State::Error};
    const auto base = fs::canonical(folder, ec);
    const auto actual = fs::canonical(path, ec);
    if (ec || actual.parent_path() != base)
        return {label, wxS("規約ファイルが見つからないか、開けません。\n配布物とファイルの場所を確認してください。"), ui::State::Error};
    const auto text = nesora::app::licenses::ReadText(actual);
    if (text.empty())
        return {label, wxS("規約ファイルを読み込めません。\n空でない UTF-8 の文書（1 MB 以下）と読み取り権限を確認してください。"), ui::State::Error};
    if (!declared)
        return {wxS("規約情報は未設定です。参考文書　") + label, text, ui::State::Warning, true};
    return {label, text, ui::State::Normal, true};
}
} // namespace

void NesoraVoiceManagerFrame::ShowTerms(bool individual)
{
    const int index = SelectedIndex();
    const auto* voice = SelectedVoice();
    if (index == wxNOT_FOUND || (individual && !voice)) return;
    const auto& character = catalog.characters[index];
    const auto base = character.folder;
    const auto styleFolder = voice ? voice->folder : fs::path{};
    const Info common = character.license, specific = voice ? voice->license : Info{};

    wxDialog dialog(this, wxID_ANY, wxS("キャラクターと話し方の利用規約"), wxDefaultPosition, wxDefaultSize,
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX);
    ui::Page(&dialog);
    const int gap = dialog.FromDIP(ui::gap);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto label = [&](ui::Type type) {
        auto* control = ui::Label(&dialog, {}, type, wxST_ELLIPSIZE_MIDDLE);
        layout->Add(control, 0, wxEXPAND | wxBOTTOM, gap);
        return control;
    };
    auto* title = label(ui::Type::Title);
    const auto subject = Text(character.name) + (voice ? wxS(" / ") + Text(voice->Label()) : wxString{});
    title->SetLabelText(subject);
    title->SetToolTip(subject);
    auto* choice = new wxChoice(&dialog, wxID_ANY);
    choice->SetName(wxS("表示する利用規約"));
    choice->Append(wxS("キャラクターの共通規約"));
    const bool hasIndividual = !specific.name.empty() || !specific.version.empty() ||
                               !specific.file.empty() || !specific.url.empty();
    if (voice) choice->Append(wxS("話し方の個別規約"));
    choice->SetSelection(individual ? 1 : 0);
    layout->Add(choice, 0, wxEXPAND | wxBOTTOM, gap);
    if (hasIndividual) {
        layout->Add(ui::Label(&dialog, wxS("上の一覧を切り替えて、共通規約と個別規約の両方をご確認ください。"),
                              ui::Type::Note), 0, wxEXPAND | wxBOTTOM, gap);
    }
    auto* metadata = label(ui::Type::Section);
    auto* source = label(ui::Type::Note);
    auto* address = label(ui::Type::Note);
    auto* body = new wxTextCtrl(&dialog, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize,
                                wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP);
    body->SetName(wxS("規約本文"));
    ui::Paint(body, ui::Surface::Content);
    layout->Add(body, 1, wxEXPAND | wxBOTTOM, gap);
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* folder = ui::Button(&dialog, wxS("文書のフォルダーを開く"));
    auto* web = ui::Button(&dialog, wxS("規約のページを開く"));
    auto* copy = ui::Button(&dialog, wxS("全文をコピー"));
    auto* close = ui::Button(&dialog, wxS("閉じる"), wxID_CANCEL);
    for (auto* button : {folder, web, copy}) buttons->Add(button, 0, wxRIGHT, gap);
    buttons->AddStretchSpacer();
    buttons->Add(close);
    layout->Add(buttons, 0, wxEXPAND);
    dialog.SetSizer(ui::Padded(&dialog, layout));

    fs::path location;
    wxString url;
    auto load = [&] {
        const bool style = choice->GetSelection() == 1;
        location = style ? styleFolder : base;
        const auto& info = style ? specific : common;
        url.clear();
        if (!info.url.empty() && Valid({{}, {}, {}, info.url})) {
            wxURI parsed(Text(info.url));
            if (parsed.HasServer() && !parsed.GetServer().empty()) url = Text(info.url);
        }
        const auto page = LoadPage(base, location, info, style, !url.empty());
        auto caption = Text(info.name);
        if (!info.version.empty()) {
            if (!caption.empty()) caption += wxS("　");
            caption += wxS("規約の版　") + Text(info.version);
        }
        auto set = [](wxStaticText* control, const wxString& text, ui::State state) {
            control->SetLabelText(text);
            control->SetToolTip(text);
            control->Show(!text.empty());
            ui::ShowState(control, state);
        };
        set(metadata, caption, ui::State::Normal);
        set(source, page.source, page.state);
        const bool badUrl = !info.url.empty() && url.empty();
        set(address, badUrl ? wxS("規約の URL が不正です。") : url, badUrl ? ui::State::Error : ui::State::Normal);
        body->ChangeValue(page.body);
        body->SetInsertionPoint(0);
        body->ShowPosition(0);
        folder->Enable(LocalFolder(base, location));
        web->Enable(!url.empty());
        web->SetToolTip(url);
        copy->Enable(page.readable);
        dialog.Layout();
    };
    choice->Bind(wxEVT_CHOICE, [&](wxCommandEvent&) { load(); });
    web->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        if (!url.empty() && !wxLaunchDefaultBrowser(url))
            feedback::Error(&dialog, wxS("規約のページを開けません"), wxS("ブラウザーを起動できませんでした。"),
                            wxS("掲載先の URL と既定のブラウザーを確認してください。"), url);
    });
    folder->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        if (!LocalFolder(base, location) || !wxLaunchDefaultApplication(Text(location.u8string())))
            feedback::Error(&dialog, wxS("フォルダーを開けません"), wxS("規約の保存先を開けませんでした。"),
                            wxS("フォルダーの場所とアクセス権限を確認してください。"));
    });
    copy->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        if (manager::CopyText(body->GetValue())) feedback::Info(this, wxS("文書をコピーしました。"));
        else feedback::Error(&dialog, wxS("コピーできません"), wxS("クリップボードに書き込めませんでした。"),
                             wxS("少し待ってからもう一度お試しください。"));
    });
    dialog.SetMinClientSize(layout->GetMinSize() + dialog.FromDIP(wxSize(32, 140)));
    auto size = dialog.FromDIP(wxSize(760, 620));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    dialog.SetSize(size);
    load();
    dialog.CentreOnParent();
    close->SetDefault();
    body->SetFocus();
    dialog.ShowModal();
}
