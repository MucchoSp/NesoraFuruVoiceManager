#pragma once

#include "VoiceCatalog.h"
#include <wx/wx.h>

class NesoraVoiceManager : public wxApp
{
public:
    bool OnInit() override;
};

class NesoraVoiceManagerFrame : public wxFrame
{
public:
    NesoraVoiceManagerFrame();

private:
    void ChooseFolder();
    void LoadFolder(const wxString& folder);
    void ShowSelection();

    VoiceCatalog catalog;
    wxStaticText* folderLabel;
    wxListBox* voiceList;
    wxStaticText* versionLabel;
    wxTextCtrl* description;
    wxString currentFolder;
};
