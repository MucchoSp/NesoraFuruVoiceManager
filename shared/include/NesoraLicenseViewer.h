// SPDX-License-Identifier: MIT
#pragma once

#include "NesoraAppInfo.h"
#include "NesoraFeedback.h"
#include <wx/clipbrd.h>
#include <wx/display.h>
#include <wx/stdpaths.h>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace nesora::app::licenses {
namespace fs = std::filesystem;

struct Document {
    const wxChar* title;
    const char* file;
    bool hasBundleCopy;
};
inline constexpr Document documents[] = {
    {wxS("利用規約"), "TERMS-OF-USE.txt", true},
    {wxS("利用ガイドライン"), "USAGE-GUIDE.txt", true},
    {wxS("ソフトウェアライセンス（MIT）"), "LICENSE.txt", false},
    {wxS("使用ライブラリ・著作権表示"), "THIRD-PARTY-NOTICES.txt", true},
};

// Help describes the executable itself, regardless of the selected character or preview engine.
inline fs::path Directory(theme::App app, const fs::path& executable)
{
    if (!executable.is_absolute()) return {};
    auto root = executable.parent_path();
#ifdef __WXOSX__
    if (root.filename() == "MacOS" && root.parent_path().filename() == "Contents" &&
        root.parent_path().parent_path().extension() == ".app")
        root = root.parent_path().parent_path().parent_path();
#endif
    if (app != theme::App::Manager &&
        wxString::FromUTF8(root.parent_path().filename().u8string()).IsSameAs(wxS("applications"), false))
        root = root.parent_path().parent_path();
    const char* slot = app == theme::App::Manager ? "manager" :
                       app == theme::App::Voice ? "voice-maker" : "prosody-maker";
    return root / "licenses" / slot;
}

struct Page {
    fs::path path;
    wxString text;
    bool snapshot = false;
};

inline wxString ReadText(const fs::path& path)
{
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return {};
    const auto size = fs::file_size(path, ec);
    if (ec || !size || size > 1024 * 1024) return {};
    std::ifstream input(path, std::ios::binary);
    std::string bytes(static_cast<size_t>(size), '\0');
    if (!input.read(bytes.data(), static_cast<std::streamsize>(size)) ||
        bytes.find('\0') != std::string::npos) return {};
    if (bytes.compare(0, 3, "\xef\xbb\xbf") == 0) bytes.erase(0, 3);
    if (bytes.find_first_not_of(" \r\t\n") == std::string::npos) return {};
    auto text = wxString::FromUTF8(bytes);
    text.Replace(wxS("\r\n"), wxS("\n"));
    return text;
}

inline Page Read(const fs::path& directory, const Document& doc)
{
    if (directory.empty()) return {};
    Page page{directory / doc.file, {}};
    std::error_code ec;
    if (doc.hasBundleCopy && !fs::exists(page.path, ec) && !ec) {
        auto initial = directory.parent_path() / doc.file;
        if (fs::is_regular_file(initial, ec)) {
            page.path = initial;
            page.snapshot = true;
        }
    }
    page.text = ReadText(page.path);
    return page;
}

inline void Show(wxFrame* parent, theme::App app, int selected)
{
    const auto directory = Directory(app, fs::u8path(wxStandardPaths::Get().GetExecutablePath().utf8_string()));
    wxDialog dialog(parent, wxID_ANY, wxS("利用規約・ライセンス"), wxDefaultPosition, wxDefaultSize,
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX);
    theme::Page(&dialog);
    const int gap = dialog.FromDIP(theme::gap);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(theme::Header(&dialog, wxString::FromUTF8(name), app), 0, wxEXPAND | wxBOTTOM, gap);
    auto* choice = new wxChoice(&dialog, wxID_ANY);
    choice->SetName(wxS("表示する文書"));
    for (const auto& doc : documents) choice->Append(doc.title);
    choice->SetSelection(selected);
    layout->Add(choice, 0, wxEXPAND | wxBOTTOM, gap);
    auto* source = theme::Label(&dialog, {}, theme::Type::Note, wxST_ELLIPSIZE_MIDDLE);
    layout->Add(source, 0, wxEXPAND | wxBOTTOM, gap);
    auto* body = new wxTextCtrl(&dialog, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize,
                                wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP);
    theme::Paint(body, theme::Surface::Content);
    layout->Add(body, 1, wxEXPAND | wxBOTTOM, gap);
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* folder = theme::Button(&dialog, wxS("文書のフォルダーを開く"));
    auto* copy = theme::Button(&dialog, wxS("全文をコピー"));
    auto* close = theme::Button(&dialog, wxS("閉じる"), wxID_CANCEL);
    buttons->Add(folder, 0, wxRIGHT, gap);
    buttons->Add(copy);
    buttons->AddStretchSpacer();
    buttons->Add(close, 0, wxLEFT, gap);
    layout->Add(buttons, 0, wxEXPAND);
    dialog.SetSizer(theme::Padded(&dialog, layout));

    fs::path location;
    auto load = [&] {
        const auto& doc = documents[choice->GetSelection()];
        const auto page = Read(directory, doc);
        const auto path = wxString::FromUTF8(page.path.u8string());
        location = page.path.parent_path();
        const bool ok = !page.text.empty();
        source->SetLabelText(page.snapshot ? wxString(wxS("初回配布時の文書を表示中　")) + path : path);
        source->SetToolTip(path);
        theme::ShowState(source, !ok ? theme::State::Error :
                         page.snapshot ? theme::State::Warning : theme::State::Normal);
        body->SetName(doc.title);
        body->ChangeValue(ok ? page.text : wxString(wxS("文書を読み込めません。\n\n"))
            + wxS("配布 ZIP をフォルダー構成を保って展開するか、ボイスマネージャーでこのアプリを修復してください。\n\n") + path);
        body->SetInsertionPoint(0);
        body->ShowPosition(0);
        copy->Enable(ok);
        std::error_code ec;
        folder->Enable(fs::is_directory(location, ec));
    };
    choice->Bind(wxEVT_CHOICE, [&](wxCommandEvent&) { load(); });
    folder->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        const auto path = wxString::FromUTF8(location.u8string());
        std::error_code ec;
        if (!fs::is_directory(location, ec) || !wxLaunchDefaultApplication(path))
            feedback::Error(&dialog, wxS("フォルダーを開けません"), wxS("文書の保存先を開けませんでした。"),
                            wxS("フォルダーの場所を確認してください。"), path);
    });
    copy->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        {
            wxLogNull quiet;
            wxClipboardLocker lock;
            if (wxTheClipboard->IsOpened() && wxTheClipboard->SetData(new wxTextDataObject(body->GetValue()))) {
                wxTheClipboard->Flush();
                feedback::Info(parent, wxS("文書をコピーしました。"));
                return;
            }
        }
        feedback::Error(&dialog, wxS("コピーできません"), wxS("クリップボードに書き込めませんでした。"),
                        wxS("少し待ってからもう一度お試しください。"));
    });
    load();
    dialog.SetMinClientSize(layout->GetMinSize() + dialog.FromDIP(wxSize(32, 140)));
    auto size = dialog.FromDIP(wxSize(760, 620));
    size.DecTo(wxDisplay(parent).GetClientArea().GetSize());
    dialog.SetSize(size);
    dialog.CentreOnParent();
    close->SetDefault();
    body->SetFocus();
    dialog.ShowModal();
}
} // namespace nesora::app::licenses
