#include "NesoraVoiceManager.h"
#include "InstallationLocation.h"

#include <wx/dirdlg.h>
#include <wx/filename.h>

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

    layout->Add(new wxStaticText(panel, wxID_ANY, wxS("声の一覧")), 0, wxALL, gap);
    voiceList = new wxListBox(panel, wxID_ANY);
    layout->Add(voiceList, 2, wxEXPAND | wxLEFT | wxRIGHT, gap);
    versionLabel = new wxStaticText(panel, wxID_ANY, wxS("バージョン　—"));
    layout->Add(versionLabel, 0, wxALL, gap);
    layout->Add(new wxStaticText(panel, wxID_ANY, wxS("説明")), 0, wxLEFT | wxRIGHT, gap);
    description = new wxTextCtrl(panel, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize,
                                 wxTE_MULTILINE | wxTE_READONLY);
    layout->Add(description, 1, wxEXPAND | wxALL, gap);
    panel->SetSizer(layout);
    CreateStatusBar();
    SetStatusText(wxS("voices フォルダーのある音諳本体のフォルダーを選んでください。"));
    SetMinClientSize(FromDIP(wxSize(380, 340)));
    SetClientSize(FromDIP(wxSize(620, 480)));

    choose->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ChooseFolder(); });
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

    if (!SaveInstallationRoot(root))
        SetStatusText(wxS("環境変数 NESORA_FURU_PATH の登録に失敗しました。"));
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
    voiceList->Clear();
    for (const auto& voice : catalog.voices)
        voiceList->Append(wxString::FromUTF8(voice.name));
    if (!catalog.voices.empty())
        voiceList->SetSelection(0);
    ShowSelection();

    auto status = wxString::Format(wxS("声 %zu 件"), catalog.voices.size());
    if (catalog.unreadable)
        status += wxString::Format(wxS("　読み込めなかったフォルダー %zu 件"), catalog.unreadable);
    SetStatusText(status);
}

void NesoraVoiceManagerFrame::ShowSelection()
{
    const int index = voiceList->GetSelection();
    wxString version = wxS("—");
    wxString details;
    if (index != wxNOT_FOUND)
    {
        const auto& voice = catalog.voices[index];
        if (!voice.version.empty())
            version = wxString::FromUTF8(voice.version);
        details = wxString::FromUTF8(voice.description);
    }
    versionLabel->SetLabelText(wxS("バージョン　") + version);
    description->ChangeValue(details);
    versionLabel->GetParent()->Layout();
}
