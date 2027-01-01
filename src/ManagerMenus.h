// SPDX-License-Identifier: MIT
#pragma once

#include <wx/wx.h>
#include <filesystem>
#include <functional>

namespace manager {
using Folder = std::filesystem::path;
using FolderSource = std::function<Folder()>;

void Click(wxButton* button);
bool CopyText(const wxString& text);
void AddButton(wxMenu& menu, wxButton* button, const wxString& label = {});

// Menu bar commands resolve the selection when used. Popups belong to a single row.
void AddFolderCommands(wxMenu& menu, wxWindow* owner, const wxString& label,
                       const FolderSource& source, bool copy = true);
void AddPopupFolder(wxMenu& menu, wxWindow* owner, const Folder& folder);
void BindFolderLabel(wxStaticText* label, const FolderSource& source);
wxPoint PopupPosition(wxWindow* list, const wxContextMenuEvent& event, const wxRect& row);
}
