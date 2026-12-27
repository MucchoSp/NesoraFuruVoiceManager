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
    void EditCharacter(bool create);
    void DuplicateCharacter();
    void DeleteCharacter();
    void ReloadSelection(const std::filesystem::path& character, const std::filesystem::path& style = {});
    void AddStyle(bool duplicate);
    void DeleteStyle();
    void LoadFolder(const wxString& folder);
    void ShowCharacter();
    void ShowSelection();
    const VoiceInfo* SelectedVoice() const;
    void OpenEditor(bool prosody);

    VoiceCatalog catalog;
    wxStaticText *folderLabel, *versionLabel, *voicePath;
    wxListBox *characterList, *voiceList;
    wxButton *editButton, *voiceButton, *prosodyButton;
    wxButton *copyCharacter, *deleteCharacter;
    wxButton *newStyle, *copyStyle, *deleteStyle;
    wxTextCtrl* description;
    wxString currentFolder, voiceMaker, prosodyMaker;
};
