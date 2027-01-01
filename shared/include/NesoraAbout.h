// SPDX-License-Identifier: MIT
#pragma once
#include "NesoraAppInfo.h"
#include "NesoraDialogs.h"
#include "NesoraLicenseViewer.h"
#include <wx/wx.h>
#include <wx/hyperlink.h>

namespace nesora::app {
inline void ShowAbout(wxFrame* parent, theme::App app, const wxString* engine)
{
    wxDialog dialog(parent, wxID_ANY, wxS("バージョン情報"));
    theme::Page(&dialog);
    const int gap = dialog.FromDIP(theme::gap);
    const int inset = dialog.FromDIP(theme::inset);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(theme::Header(&dialog, wxString::FromUTF8(name), app), 0, wxEXPAND | wxBOTTOM, inset);
    auto* grid = new wxFlexGridSizer(2, gap, inset);
    auto addLine = [&](const wxString& label, const wxString& text) {
        grid->Add(theme::Label(&dialog, label, theme::Type::Section));
        grid->Add(theme::Label(&dialog, text, theme::Type::Body));
    };
    addLine(wxS("バージョン"), wxString::FromUTF8(version));
    if (engine) addLine(wxS("最後に使用した音諳本体"), engine->empty() ? wxString(wxS("未読み込み")) : *engine);
    addLine(wxS("作者"), wxS("MucchoSP"));
    layout->Add(grid, 0, wxBOTTOM, inset);
    auto* links = new wxBoxSizer(wxHORIZONTAL);
    auto addLink = [&](const wxString& label, const char* url) {
        links->Add(new wxHyperlinkCtrl(&dialog, wxID_ANY, label, wxString::FromUTF8(url)),
                   0, wxALIGN_CENTER_VERTICAL | wxRIGHT, inset);
    };
    if (*homepage) addLink(wxS("公式ホームページ"), homepage);
    addLink(wxS("GitHub"), repository);
    links->AddStretchSpacer();
    auto* close = theme::Button(&dialog, wxS("閉じる"), wxID_OK);
    close->SetDefault();
    close->SetFocus();
    links->Add(close);
    layout->Add(links, 0, wxEXPAND);
    dialog.SetSizerAndFit(theme::Padded(&dialog, layout));
    dialog.CentreOnParent();
    dialog.ShowModal();
}

inline void AddHelp(wxFrame* frame, wxMenuBar* menus, theme::App app, const wxString& guide, const wxString* engine = nullptr)
{
    auto* help = new wxMenu;
    help->Append(wxID_HELP, wxS("使用方法…\tF1"));
    frame->Bind(wxEVT_MENU, [frame, guide](wxCommandEvent&) {
        dialogs::Notice(frame, wxS("使用方法"), guide);
    }, wxID_HELP);
    help->AppendSeparator();
    for (int i = 0; i < static_cast<int>(std::size(licenses::documents)); ++i) {
        const auto id = help->Append(wxID_ANY, wxString(licenses::documents[i].title) + wxS("…"))->GetId();
        frame->Bind(wxEVT_MENU, [frame, app, i](wxCommandEvent&) { licenses::Show(frame, app, i); }, id);
    }
    help->AppendSeparator();
    auto link = [frame, help](const wxString& label, const char* url) {
        const auto id = help->Append(wxID_ANY, label)->GetId();
        frame->Bind(wxEVT_MENU, [frame, url](wxCommandEvent&) {
            const auto address = wxString::FromUTF8(url);
            if (!wxLaunchDefaultBrowser(address))
                feedback::Error(frame, wxS("ページを開けません"), wxS("ブラウザーを起動できませんでした。"),
                                wxS("詳細の URL をコピーしてブラウザーで開いてください。"), address);
        }, id);
    };
    if (*homepage) link(wxS("公式ホームページ"), homepage);
    link(wxS("GitHub"), repository);
    help->AppendSeparator();
    help->Append(wxID_ABOUT, wxS("バージョン情報…"));
    menus->Append(help, wxS("ヘルプ(&H)"));
    frame->Bind(wxEVT_MENU, [frame, app, engine](wxCommandEvent&) { ShowAbout(frame, app, engine); }, wxID_ABOUT);
}
}
