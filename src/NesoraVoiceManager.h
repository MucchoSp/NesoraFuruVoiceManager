#pragma once

#include "VoiceCatalog.h"
#include <wx/wx.h>

class NesoraVoiceManager : public wxApp
{
public:
    bool OnInit() override;
    int OnRun() override;
};

class NesoraVoiceManagerFrame : public wxFrame
{
public:
    explicit NesoraVoiceManagerFrame(bool openingCharacter = false);
#ifdef __WXMSW__
    void ImportCharacter(const wxString& file = {});
#endif

private:
    void ChooseFolder();
    void EditCharacter(bool create);
    void DuplicateCharacter();
    void DeleteCharacter();
    bool ReloadSelection(const std::filesystem::path& character, const std::filesystem::path& style = {});
    void AddStyle(bool duplicate);
    void DeleteStyle();
    bool LoadFolder(const wxString& folder);
    int SelectedIndex() const;
    void FilterCharacters();
    void ShowCharacter();
    void ShowSelection();
    void ShowTerms(bool individual);
#ifdef __WXMSW__
    void ExportCharacter();
    void ConfigureVoiceAssociation();
#endif
    const VoiceInfo* SelectedVoice() const;
    void OpenEditor(bool prosody);

    VoiceCatalog catalog;
    wxStaticText *folderLabel, *characterCount;
    class CharacterList* characterList;
    class CharacterProfile* profile;
    class ManagerPreview* preview;
    class wxSearchCtrl* search;
    wxListBox* voiceList;
    wxButton *editButton, *voiceButton, *prosodyButton;
    wxButton *copyCharacter, *deleteCharacter;
    wxButton *newStyle, *copyStyle, *deleteStyle;
    wxString currentFolder, voiceMaker, prosodyMaker;
};
