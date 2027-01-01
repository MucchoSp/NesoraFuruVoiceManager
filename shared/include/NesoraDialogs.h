// SPDX-License-Identifier: MIT
#pragma once

#include "NesoraFeedback.h"
#include "NesoraDocumentFile.h"
#include <wx/wx.h>
#include <wx/filename.h>
#include <filesystem>

namespace nesora::dialogs {
// The explicit IDs preserve the results of the original two- and three-button dialogs.
inline int Message(wxWindow* owner, const wxString& title, const wxString& question,
                   const wxString& detail, const wxString& primary, const wxString& alternative = {},
                   long style = wxICON_QUESTION | wxCANCEL_DEFAULT)
{
    wxDialog dialog(owner, wxID_ANY, title, wxDefaultPosition, wxDefaultSize,
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    const bool notice = primary.empty();
    auto* layout = feedback::MessageBody(dialog, notice ? wxART_INFORMATION :
        (style & wxICON_WARNING) ? wxART_WARNING : wxART_QUESTION, question, detail);
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->AddStretchSpacer();
    auto add = [&](const wxString& text, int id) {
        auto* button = theme::Button(&dialog, text, id);
        buttons->Add(button, 0, wxLEFT, dialog.FromDIP(theme::gap));
        button->Bind(wxEVT_BUTTON, [&dialog, id](wxCommandEvent&) { dialog.EndModal(id); });
        return button;
    };
    auto* first = add(notice ? wxString(wxS("閉じる")) : primary, alternative.empty() ? wxID_OK : wxID_YES);
    if (!alternative.empty()) add(alternative, wxID_NO);
    auto* focus = first;
    if (!notice) {
        auto* cancel = add(wxS("キャンセル"), wxID_CANCEL);
        if (style & wxCANCEL_DEFAULT) focus = cancel;
        dialog.SetEscapeId(wxID_CANCEL);
    }
    focus->SetDefault();
    focus->SetFocus();
    layout->Add(buttons, 0, wxEXPAND);
    dialog.SetSizerAndFit(theme::Padded(&dialog, layout));
    dialog.CentreOnParent();
    return dialog.ShowModal();
}

inline void Notice(wxWindow* owner, const wxString& title, const wxString& text)
{
    Message(owner, title, title, text, {});
}

inline bool Confirm(wxWindow* owner, const wxString& title, const wxString& question,
                    const wxString& action, const wxString& detail = {})
{
    return Message(owner, title, question, detail, action) == wxID_OK;
}

inline int Unsaved(wxWindow* owner, const wxString& document, const wxString& kind)
{
    return Message(owner, wxS("未保存の変更"), wxS("「") + document + wxS("」の") + kind + wxS("に変更があります。"),
                   wxS("変更を保存しますか？"), wxS("保存"), wxS("変更を破棄"), wxICON_QUESTION);
}

inline bool Overwrite(wxWindow* owner, const wxString& filename, const wxString& detail = {})
{
    return Confirm(owner, wxS("上書きの確認"),
                   wxS("「") + wxFileName(filename).GetFullName() + wxS("」を上書きしますか？"),
                   wxS("上書き"), detail.empty() ? filename : detail + "\n\n" + filename);
}

enum class Resolution { Reload, SaveAs, Cancel };

inline Resolution ExternalChange(wxWindow* owner, const wxString& document, const wxString& path,
                                 const wxString& copyNote = {})
{
    wxString detail = wxS("再読み込みすると、編集中の変更は破棄されます。\n");
    detail += copyNote.empty() ? wxString(wxS("変更を残すには、別の保存先を選んでください。")) : copyNote;
    const int answer = Message(owner, wxS("外部での変更"),
        wxS("「") + document + wxS("」のファイルが外部で変更または削除されました。"),
        detail + "\n\n" + path, wxS("再読み込み"), wxS("名前を付けて保存…"), wxICON_WARNING | wxCANCEL_DEFAULT);
    switch (answer) {
    case wxID_YES: return Resolution::Reload;
    case wxID_NO: return Resolution::SaveAs;
    default: return Resolution::Cancel;
    }
}

inline bool SameFile(const std::filesystem::path& a, const std::filesystem::path& b)
{
    if (a.empty() || b.empty()) return false;
    std::error_code ec;
    return std::filesystem::equivalent(a, b, ec) ||
           wxFileName(wxString::FromUTF8(a.u8string())).SameAs(wxFileName(wxString::FromUTF8(b.u8string())));
}

}
