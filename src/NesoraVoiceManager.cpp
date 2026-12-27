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
    wxInitAllImageHandlers();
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
    auto* choose = new wxButton(panel, wxID_OPEN, wxS("フォルダーを選ぶ…"));
    auto* toolbar = new wxBoxSizer(wxHORIZONTAL);
    auto* create = new wxButton(panel, wxID_NEW, wxS("キャラクターを作成…"));
    editButton = new wxButton(panel, wxID_EDIT, wxS("キャラクターを編集…"));
    auto* refresh = new wxButton(panel, wxID_REFRESH, wxS("再読み込み"));
    for (auto button : {choose, refresh, create, editButton}) toolbar->Add(button, 0, wxRIGHT, gap);
    layout->Add(toolbar, 0, wxALL, gap);
    create->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { EditCharacter(true); });
    editButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { EditCharacter(false); });
    refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (!currentFolder.empty()) LoadFolder(currentFolder); });
    folderLabel = new wxStaticText(panel, wxID_ANY, wxS("フォルダー未選択"),
                                   wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE);
    layout->Add(folderLabel, 0, wxEXPAND | wxLEFT | wxRIGHT, gap);

    auto* lists = new wxBoxSizer(wxHORIZONTAL);
    auto* characterActions = new wxBoxSizer(wxHORIZONTAL);
    auto* styleActions = new wxBoxSizer(wxHORIZONTAL);
    auto column = [&](const wxString& label, wxSizer* commands) {
        auto* group = new wxBoxSizer(wxVERTICAL);
        auto* heading = new wxStaticText(panel, wxID_ANY, label);
        heading->SetFont(GetFont().Bold());
        group->Add(heading, 0, wxBOTTOM, gap / 2);
        auto* list = new wxListBox(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxLB_HSCROLL);
        list->SetName(label);
        group->Add(list, 1, wxEXPAND);
        group->Add(commands, 0, wxEXPAND | wxTOP, gap / 2);
        lists->Add(group, 1, wxEXPAND | wxRIGHT, gap);
        return list;
    };
    characterList = column(wxS("キャラクター"), characterActions);
    voiceList = column(wxS("話し方"), styleActions);
    copyCharacter = new wxButton(panel, wxID_ANY, wxS("キャラクターを複製…"));
    deleteCharacter = new wxButton(panel, wxID_ANY, wxS("キャラクターを削除…"));
    characterActions->Add(copyCharacter, 1, wxRIGHT, gap / 2);
    characterActions->Add(deleteCharacter, 1);
    copyCharacter->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { DuplicateCharacter(); });
    deleteCharacter->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { DeleteCharacter(); });
    newStyle = new wxButton(panel, wxID_ANY, wxS("新規作成…"));
    copyStyle = new wxButton(panel, wxID_ANY, wxS("複製…"));
    deleteStyle = new wxButton(panel, wxID_ANY, wxS("削除…"));
    styleActions->Add(newStyle, 1, wxRIGHT, gap / 2);
    styleActions->Add(copyStyle, 1, wxRIGHT, gap / 2);
    styleActions->Add(deleteStyle, 1);
    newStyle->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { AddStyle(false); });
    copyStyle->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { AddStyle(true); });
    deleteStyle->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { DeleteStyle(); });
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
    SetMinClientSize(FromDIP(wxSize(630, 390)));
    SetClientSize(FromDIP(wxSize(760, 540)));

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
        SetStatusText(wxS("「キャラクターを作成」で voices と最初の声を作成できます。"));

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
        characterList->Append(wxString::FromUTF8(character.name) + (character.duplicateId ? wxS("　[ID 重複]") : wxS("")) +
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
            auto label = wxString::FromUTF8(voice.Label());
            if (voice.styleName.empty() && voice.name != character.name && voice.name != voice.style)
                label += wxS("　／　") + wxString::FromUTF8(voice.name);
            if (!voice.id.empty() && voice.id == character.defaultVoiceId && !voice.duplicateId) label += wxS("　[既定]");
            if (voice.format == VoiceInfo::Format::Unsupported) label += wxS("　[未対応の形式]");
            if (voice.duplicateId) label += wxS("　[ID 重複]");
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
    const bool supported = voice && voice->format != VoiceInfo::Format::Unsupported;
    const bool hasCharacter = characterList->GetSelection() != wxNOT_FOUND;
    for (auto* button : {editButton, copyCharacter, deleteCharacter, newStyle}) button->Enable(hasCharacter);
    copyStyle->Enable(supported);
    const bool last = voice && catalog.characters[characterList->GetSelection()].voices.size() == 1;
    deleteStyle->Enable(supported && !last);
    deleteStyle->SetToolTip(last ? wxS("最後の話し方は削除できません。先に別の話し方を作成してください。")
                                 : wxS("選択した話し方を削除し、データを退避します。"));
    voiceButton->Enable(supported);
    prosodyButton->Enable(supported);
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
        if (!supported) details = wxS("未対応の声ファイル形式です。対応するバージョンの音諳を使用してください。\n") + details;
        else if (voice->format == VoiceInfo::Format::V2) heading += wxS("　形式 2");
        else heading += voice->format == VoiceInfo::Format::V1 ? wxS("　形式 1") : wxS("　従来形式");
        if (!character.reading.empty()) details = wxS("読み　") + wxString::FromUTF8(character.reading) + "\n" + details;
        if (voice->duplicateId) details = wxS("同じ ID の話し方が複数あります。\n") + details;
        if (!voice->id.empty()) details += wxS("\n声の ID　") + wxString::FromUTF8(voice->id);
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
