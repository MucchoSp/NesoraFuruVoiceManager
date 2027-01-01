// SPDX-License-Identifier: MIT
#include "ManagerMenus.h"
#include <NesoraFeedback.h>
#include <wx/clipbrd.h>
#include <wx/dataobj.h>

namespace manager {
namespace feedback = nesora::feedback;
namespace {
bool Available(const Folder& folder)
{
    std::error_code error;
    return folder.is_absolute() && std::filesystem::is_directory(folder, error);
}

void UseFolder(wxWindow* owner, Folder folder, bool copy)
{
    if (folder.empty()) return;
    const auto path = wxString::FromUTF8(folder.make_preferred().u8string());
    if (!Available(folder)) {
        feedback::Error(owner, wxS("フォルダーを確認できません"), wxS("対象のフォルダーが見つかりません。"),
                        wxS("場所とアクセス権限を確認し、Ctrl+R で再読み込みしてください。"), path);
        return;
    }
    if (copy) {
        if (CopyText(path)) feedback::Info(owner, wxS("フォルダーのパスをコピーしました。　") + path);
        else feedback::Error(owner, wxS("パスをコピーできません"), wxS("クリップボードに書き込めません。"),
                             wxS("しばらく待ってから、もう一度お試しください。"), path);
    } else if (wxLaunchDefaultApplication(path)) {
        feedback::Info(owner, wxS("フォルダーを開きました。　") + path);
    } else {
        feedback::Error(owner, wxS("フォルダーを開けません"), wxS("フォルダーの表示に失敗しました。"),
                        wxS("場所とアクセス権限を確認してください。"), path);
    }
}
} // namespace

bool CopyText(const wxString& text)
{
    wxLogNull quiet; // The caller reports clipboard failures in Japanese.
    auto* clipboard = wxTheClipboard;
    wxClipboardLocker lock(clipboard);
    if (!clipboard->IsOpened() || !clipboard->SetData(new wxTextDataObject(text))) return false;
    clipboard->Flush();
    return true;
}

void Click(wxButton* button)
{
    if (!button || !button->IsEnabled()) return;
    wxCommandEvent event(wxEVT_BUTTON, button->GetId());
    event.SetEventObject(button);
    button->HandleWindowEvent(event);
}

void AddButton(wxMenu& menu, wxButton* button, const wxString& label)
{
    auto* item = menu.Append(wxID_ANY, label.empty() ? button->GetLabel() : label);
    item->Enable(button->IsEnabled());
    menu.Bind(wxEVT_MENU, [button](wxCommandEvent&) { Click(button); }, item->GetId());
}

void AddFolderCommands(wxMenu& menu, wxWindow* owner, const wxString& label,
                       const FolderSource& source, bool copy)
{
    auto add = [&](const wxString& text, bool copying) {
        const int id = menu.Append(wxID_ANY, text)->GetId();
        wxGetTopLevelParent(owner)->Bind(wxEVT_UPDATE_UI, [source](wxUpdateUIEvent& e) {
            e.Enable(Available(source()));
        }, id);
        menu.Bind(wxEVT_MENU, [owner, source, copying](wxCommandEvent&) {
            UseFolder(owner, source(), copying);
        }, id);
    };
    add(label + wxS("を開く"), false);
    if (copy) add(label + wxS("のパスをコピー"), true);
}

void AddPopupFolder(wxMenu& menu, wxWindow* owner, const Folder& folder)
{
    const bool available = Available(folder);
    for (bool copy : {false, true}) {
        auto* item = menu.Append(wxID_ANY, copy ? wxS("フォルダーのパスをコピー") : wxS("フォルダーを開く"));
        item->Enable(available);
        menu.Bind(wxEVT_MENU, [owner, folder, copy](wxCommandEvent&) {
            UseFolder(owner, folder, copy);
        }, item->GetId());
    }
}

void BindFolderLabel(wxStaticText* label, const FolderSource& source)
{
    label->Bind(wxEVT_CONTEXT_MENU, [label, source](wxContextMenuEvent& event) {
        wxMenu menu;
        AddPopupFolder(menu, label, source());
        label->PopupMenu(&menu, PopupPosition(label, event, label->GetClientRect()));
    });
}

wxPoint PopupPosition(wxWindow* list, const wxContextMenuEvent& event, const wxRect& row)
{
    if (event.GetPosition() != wxDefaultPosition) return list->ScreenToClient(event.GetPosition());
    const auto visible = list->GetClientRect().Intersect(row);
    return visible.IsEmpty() ? wxPoint(4, 4) : visible.GetBottomLeft();
}
} // namespace manager
