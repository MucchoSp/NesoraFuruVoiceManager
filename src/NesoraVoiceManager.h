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
    void ShowCharacter();
    void ShowSelection();
    const VoiceInfo* SelectedVoice() const;
    void OpenEditor(bool prosody);

    VoiceCatalog catalog;
    wxStaticText *folderLabel, *versionLabel, *voicePath;
    wxListBox *characterList, *voiceList;
    wxButton *voiceButton, *prosodyButton;
    wxTextCtrl* description;
    wxString currentFolder, voiceMaker, prosodyMaker;
};
