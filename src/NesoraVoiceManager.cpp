#include "NesoraVoiceManager.h"
#include "InstallationLocation.h"

#include <wx/dirdlg.h>
#include <wx/filename.h>
#include <wx/filedlg.h>
#include <wx/utils.h>

namespace fs = std::filesystem;

wxIMPLEMENT_APP(NesoraVoiceManager);

bool NesoraVoiceManager::OnInit()
{
    auto* frame = new NesoraVoiceManagerFrame();
    frame->Show();
    return true;
}

NesoraVoiceManagerFrame::NesoraVoiceManagerFrame()
    : wxFrame(nullptr, wxID_ANY, wxS("音諳ボイスマネージャー"))
{
    auto* panel = new wxPanel(this);
    const int gap = FromDIP(10);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* choose = new wxButton(panel, wxID_OPEN, wxS("声を表示するフォルダーを選ぶ…"));
    layout->Add(choose, 0, wxALL, gap);
    folderLabel = new wxStaticText(panel, wxID_ANY, wxS("フォルダー未選択"),
                                   wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE);
    layout->Add(folderLabel, 0, wxEXPAND | wxLEFT | wxRIGHT, gap);

    auto* lists = new wxBoxSizer(wxHORIZONTAL);
    auto column = [&](const wxString& label) {
        auto* group = new wxBoxSizer(wxVERTICAL);
        auto* heading = new wxStaticText(panel, wxID_ANY, label);
        heading->SetFont(GetFont().Bold());
        group->Add(heading, 0, wxBOTTOM, gap / 2);
        auto* list = new wxListBox(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxLB_HSCROLL);
        list->SetName(label);
        group->Add(list, 1, wxEXPAND);
        lists->Add(group, 1, wxEXPAND | wxRIGHT, gap);
        return list;
    };
    characterList = column(wxS("キャラクター"));
    voiceList = column(wxS("話し方"));
    layout->Add(lists, 2, wxEXPAND | wxLEFT | wxTOP, gap);
    versionLabel = new wxStaticText(panel, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
    versionLabel->SetFont(GetFont().Bold());
    layout->Add(versionLabel, 0, wxEXPAND | wxALL, gap);
    description = new wxTextCtrl(panel, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize,
                                 wxTE_MULTILINE | wxTE_READONLY);
    layout->Add(description, 1, wxEXPAND | wxLEFT | wxRIGHT, gap);
    voicePath = new wxStaticText(panel, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE);
    layout->Add(voicePath, 0, wxEXPAND | wxALL, gap);
    auto* actions = new wxBoxSizer(wxHORIZONTAL);
    voiceButton = new wxButton(panel, wxID_ANY, wxS("声制作器で開く"));
    prosodyButton = new wxButton(panel, wxID_ANY, wxS("韻律制作器で開く"));
    actions->Add(voiceButton, 1, wxRIGHT, gap);
    actions->Add(prosodyButton, 1);
    layout->Add(actions, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    panel->SetSizer(layout);
    CreateStatusBar();
    SetStatusText(wxS("voices フォルダーのある音諳本体のフォルダーを選んでください。"));
    SetMinClientSize(FromDIP(wxSize(460, 390)));
    SetClientSize(FromDIP(wxSize(700, 520)));

    choose->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ChooseFolder(); });
    characterList->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { ShowCharacter(); });
    voiceButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OpenEditor(false); });
    prosodyButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OpenEditor(true); });
    ShowSelection();
    voiceList->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { ShowSelection(); });

    const auto root = GetInstallationRoot();
    if (root.empty())
    {
        SetStatusText(wxS("マネージャーの配置場所を取得できませんでした。"));
        return;
    }
    currentFolder = root;
    folderLabel->SetLabelText(root);
    folderLabel->SetToolTip(root);
    if (wxDirExists(wxFileName(root, wxS("voices")).GetFullPath()))
        LoadFolder(root);
    else
        SetStatusText(wxS("本体フォルダー内に voices が見つかりません。"));

    if (wxDirExists(wxFileName(root, wxS("voices")).GetFullPath()) && !SaveInstallationRoot(root))
        SetStatusText(wxS("本体の場所を location.txt に保存できませんでした。"));
}

void NesoraVoiceManagerFrame::ChooseFolder()
{
    wxDirDialog dialog(this, wxS("音諳本体のフォルダーを選んでください"), currentFolder,
                       wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK)
        LoadFolder(dialog.GetPath());
}

void NesoraVoiceManagerFrame::LoadFolder(const wxString& folder)
{
    try
    {
        catalog = ReadVoiceCatalog(std::filesystem::u8path(folder.utf8_string()));
    }
    catch (const std::filesystem::filesystem_error&)
    {
        wxMessageBox(wxS("選んだフォルダー内の voices を開けませんでした。\n")
                     wxS("voices があり、中身を読み取れることを確認してください。"),
                     wxS("声の一覧を開けません"), wxOK | wxICON_WARNING, this);
        return;
    }
    currentFolder = folder;
    folderLabel->SetLabelText(folder);
    folderLabel->SetToolTip(folder);
    characterList->Clear();
    size_t count = 0;
    for (const auto& character : catalog.characters) {
        characterList->Append(wxString::FromUTF8(character.name) +
                              wxString::Format(wxS("　(%zu)"), character.voices.size()));
        count += character.voices.size();
    }
    if (!catalog.characters.empty()) characterList->SetSelection(0);
    ShowCharacter();

    auto status = wxString::Format(wxS("キャラクター %zu 件　話し方 %zu 件"), catalog.characters.size(), count);
    if (catalog.unreadable)
        status += wxString::Format(wxS("　読み込めなかったフォルダー %zu 件"), catalog.unreadable);
    SetStatusText(status);
}

void NesoraVoiceManagerFrame::ShowCharacter()
{
    voiceList->Clear();
    const int index = characterList->GetSelection();
    if (index != wxNOT_FOUND) {
        const auto& character = catalog.characters[index];
        for (const auto& voice : character.voices) {
            auto label = voice.style.empty() ? wxString(wxS("標準（直下）")) : wxString::FromUTF8(voice.style);
            if (voice.name != character.name && voice.name != voice.style)
                label += wxS("　／　") + wxString::FromUTF8(voice.name);
            voiceList->Append(label);
        }
        voiceList->SetSelection(0);
    }
    ShowSelection();
}

const VoiceInfo* NesoraVoiceManagerFrame::SelectedVoice() const
{
    const int character = characterList->GetSelection(), voice = voiceList->GetSelection();
    if (character == wxNOT_FOUND || voice == wxNOT_FOUND) return nullptr;
    return &catalog.characters[character].voices[voice];
}

void NesoraVoiceManagerFrame::ShowSelection()
{
    const auto* voice = SelectedVoice();
    voiceButton->Enable(voice != nullptr);
    prosodyButton->Enable(voice != nullptr);
    wxString heading = wxS("話し方を選択してください"), details, folder;
    if (voice) {
        const auto& character = catalog.characters[characterList->GetSelection()];
        heading = wxString::FromUTF8(voice->name);
        if (!voice->version.empty()) heading += wxS("　バージョン　") + wxString::FromUTF8(voice->version);
        details = wxString::FromUTF8(character.description);
        if (voice->description != character.description && !voice->description.empty()) {
            if (!details.empty()) details += "\n\n";
            details += wxString::FromUTF8(voice->description);
        }
        folder = wxString::FromUTF8(voice->folder.u8string());
    }
    versionLabel->SetLabelText(heading);
    description->ChangeValue(details);
    voicePath->SetLabelText(folder);
    voicePath->SetToolTip(folder);
    versionLabel->GetParent()->Layout();
}

void NesoraVoiceManagerFrame::OpenEditor(bool prosody)
{
    const auto* voice = SelectedVoice();
    if (!voice) return;
    const auto folder = wxString::FromUTF8(voice->folder.u8string());
    if (!wxFileExists(wxFileName(folder, "voice.json").GetFullPath())) {
        wxMessageBox(wxS("選んだ話し方の voice.json が見つかりません。\n") + folder,
                     wxS("声を開けません"), wxOK | wxICON_WARNING, this);
        return;
    }

    auto& editor = prosody ? prosodyMaker : voiceMaker;
    const wxString tool = prosody ? "ProsodyMaker" : "VoiceMaker";
    wxString filename = "NesoraFuru" + tool;
#ifdef __WXMSW__
    filename += ".exe";
#endif
    if (editor.empty()) {
        auto path = fs::u8path(GetInstallationRoot().utf8_string()) / "applications" /
                    tool.utf8_string() / filename.utf8_string();
        editor = wxString::FromUTF8(path.u8string());
    }
    if (!wxFileExists(editor)) {
        wxFileDialog choose(this, filename + wxS(" の場所を選択"), {}, filename,
                            wxFileSelectorDefaultWildcardStr, wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (choose.ShowModal() != wxID_OK) return;
        editor = choose.GetPath();
    }
    // Pass the exact directory as one argument even with spaces and non-ASCII names.
    const wchar_t* args[] = {editor.wc_str(), folder.wc_str(), nullptr};
    if (wxExecute(args, wxEXEC_ASYNC) <= 0) {
        wxMessageBox(wxS("制作器を起動できませんでした。\n") + editor,
                     wxS("起動エラー"), wxOK | wxICON_ERROR, this);
        editor.clear();
    }
}
