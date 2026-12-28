#include <NesoraTheme.h>
#include <NesoraAbout.h>
#include <NesoraFeedback.h>
#include <NesoraPreferences.h>
#include <wx/iconbndl.h>
#include "NesoraVoiceManager.h"
#include "CharacterBrowser.h"
#include "ManagerPreview.h"
#include <wx/srchctrl.h>
#include "InstallationLocation.h"

#include <wx/dirdlg.h>
#include <wx/filename.h>
#include <wx/filedlg.h>
#include <wx/utils.h>
#ifdef __WXMSW__
#include <wx/notebook.h>
#include "Packages.h"
void AddPackagePages(wxNotebook* tabs, wxFrame* frame, wxMenuBar* menus);
#endif

namespace fs = std::filesystem;
namespace feedback = nesora::feedback;
namespace ui = nesora::theme;

wxIMPLEMENT_APP(NesoraVoiceManager);

int NesoraVoiceManager::OnRun()
{
    if (argc == 3 && wxString(argv[1]) == "--preview") return RunManagerPreview(argv[2]);
    return wxApp::OnRun();
}

bool NesoraVoiceManager::OnInit()
{
    if (argc == 3 && wxString(argv[1]) == "--preview") return true;
#ifdef __WXMSW__
    std::vector<std::wstring> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    if (!args.empty() && args.front() == L"--nesora-update") {
        try {
            packages::Installation::FinishSelfUpdate(args);
        } catch (const std::exception& e) {
            feedback::Error(nullptr, wxS("マネージャーを更新できません"), wxString::FromUTF8(e.what()),
                            wxS("他のマネージャーを終了し、導入先とバックアップを確認してください。"));
        }
        return false;
    }
#endif
    wxInitAllImageHandlers();
    auto* frame = new NesoraVoiceManagerFrame();
    SetTopWindow(frame);
    frame->Show();
#ifdef __WXMSW__
    const auto status = packages::Installation::RestartStatus(args);
    if (!status.empty()) feedback::Info(frame, wxString::FromUTF8(status));
#endif
    return true;
}

NesoraVoiceManagerFrame::NesoraVoiceManagerFrame()
    : wxFrame(nullptr, wxID_ANY, wxString::FromUTF8(nesora::app::name))
{
#ifdef __WXMSW__
    SetIcons(wxIconBundle(wxS("NESORA_APP_ICON"), nullptr));
    auto* tabs = new wxNotebook(this, wxID_ANY);
    auto* panel = new wxScrolledWindow(tabs);
    tabs->SetFont(ui::Font(ui::Type::Body));
    tabs->AddPage(panel, wxS("キャラクター"));
#else
    wxNotebook* tabs = nullptr;
    auto* panel = new wxScrolledWindow(this);
#endif
    ui::Page(panel);
    const int tight = FromDIP(ui::tight), gap = FromDIP(ui::gap), inset = FromDIP(ui::inset);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* header = ui::Header(panel, wxS("キャラクターと話し方"));
    search = new wxSearchCtrl(panel, wxID_ANY, {}, wxDefaultPosition, FromDIP(wxSize(220, ui::buttonHeight)));
    search->SetName(wxS("キャラクター検索"));
    search->SetDescriptiveText(wxS("名前・読みで検索"));
    header->Add(search, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, inset);
    auto* choose = ui::Button(panel, wxS("フォルダーを開く…"), wxID_OPEN);
    auto* refresh = ui::Button(panel, wxS("再読み込み"), wxID_REFRESH);
    header->Add(choose, 0, wxRIGHT, gap);
    header->Add(refresh);
    layout->Add(header, 0, wxEXPAND);
    refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (currentFolder.empty()) return;
        const int index = SelectedIndex();
        const auto* voice = SelectedVoice();
        // ReloadSelection rebuilds the catalog, so keep copies of both paths.
        const auto character = index == wxNOT_FOUND ? fs::path{} : catalog.characters[index].folder;
        const auto style = voice ? voice->folder : fs::path{};
        ReloadSelection(character, style);
    });
    folderLabel = ui::Label(panel, wxS("フォルダー未選択"), ui::Type::Note, wxST_ELLIPSIZE_MIDDLE);
    layout->Add(folderLabel, 0, wxEXPAND | wxTOP, tight);

    auto* lists = new wxBoxSizer(wxHORIZONTAL);
    auto column = [&](wxStaticText* heading, wxWindow* list, int weight) {
        auto* group = new wxBoxSizer(wxVERTICAL);
        group->Add(heading, 0, wxBOTTOM, tight);
        list->SetMinSize(FromDIP(wxSize(160, 140)));
        group->Add(list, 1, wxEXPAND);
        auto* commands = new wxBoxSizer(wxHORIZONTAL);
        group->Add(commands, 0, wxEXPAND | wxTOP, gap);
        lists->Add(group, weight, wxEXPAND);
        return commands;
    };
    auto command = [&](wxBoxSizer* row, const wxString& label, const wxString& name, wxWindowID id = wxID_ANY) {
        auto* button = new wxButton(panel, id, label, wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        button->SetName(name);
        button->SetToolTip(name);
        ui::SizeButton(button);
        if (row->GetItemCount()) row->AddSpacer(tight);
        row->Add(button, 3);
        return button;
    };
    characterCount = ui::Label(panel, wxS("キャラクター"), ui::Type::Section);
    characterList = new CharacterList(panel, catalog);
    auto* characterActions = column(characterCount, characterList, 10);
    auto* create = command(characterActions, wxS("作成…"), wxS("キャラクターを作成"), wxID_NEW);
    editButton = command(characterActions, wxS("編集…"), wxS("キャラクターを編集"), wxID_EDIT);
    copyCharacter = command(characterActions, wxS("複製…"), wxS("キャラクターを複製"));
    deleteCharacter = command(characterActions, wxS("削除…"), wxS("キャラクターを削除"));
    create->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { EditCharacter(true); });
    editButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { EditCharacter(false); });
    copyCharacter->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { DuplicateCharacter(); });
    deleteCharacter->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { DeleteCharacter(); });
    lists->AddSpacer(inset);
    voiceList = new wxListBox(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxLB_HSCROLL);
    voiceList->SetName(wxS("話し方"));
    ui::Paint(voiceList, ui::Surface::Content);
    auto* styleActions = column(ui::Label(panel, wxS("話し方"), ui::Type::Section), voiceList, 8);
    newStyle = command(styleActions, wxS("新規作成…"), wxS("話し方を新規作成"));
    styleActions->GetItem(newStyle)->SetProportion(4);
    copyStyle = command(styleActions, wxS("複製…"), wxS("話し方を複製"));
    deleteStyle = command(styleActions, wxS("削除…"), wxS("話し方を削除"));
    newStyle->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { AddStyle(false); });
    copyStyle->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { AddStyle(true); });
    deleteStyle->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { DeleteStyle(); });
    auto* browser = new wxBoxSizer(wxHORIZONTAL);
    auto* selection = new wxBoxSizer(wxVERTICAL);
    selection->Add(lists, 1, wxEXPAND);
    preview = new ManagerPreview(panel);
    selection->Add(preview, 0, wxEXPAND | wxTOP, inset);
    browser->Add(selection, 18, wxEXPAND | wxRIGHT, inset);
    auto* info = new wxBoxSizer(wxVERTICAL);
    info->Add(ui::Label(panel, wxS("プロフィール"), ui::Type::Section), 0, wxBOTTOM, tight);
    profile = new CharacterProfile(panel);
    profile->SetMinSize(FromDIP(wxSize(226, 330)));
    info->Add(profile, 1, wxEXPAND);
    browser->Add(info, 10, wxEXPAND);
    layout->Add(browser, 1, wxEXPAND | wxTOP, inset);

    auto* actions = new wxBoxSizer(wxHORIZONTAL);
    voiceButton = ui::Launcher(panel, wxS("声制作器で開く"), ui::App::Voice);
    prosodyButton = ui::Launcher(panel, wxS("韻律制作器で開く"), ui::App::Prosody);
    actions->Add(voiceButton, 1);
    actions->AddSpacer(inset);
    actions->Add(prosodyButton, 1);
    layout->Add(actions, 0, wxEXPAND | wxTOP, inset);
    nesora::Scrollable(panel, ui::Padded(panel, layout), wxSize(740, 490));
    auto* menus = new wxMenuBar;
    feedback::Install(this, false);
    auto click = [](wxButton* button) {
        if (!button->IsEnabled()) return;
        wxCommandEvent event(wxEVT_BUTTON, button->GetId());
        event.SetEventObject(button);
        button->HandleWindowEvent(event);
    };
    auto action = [this, panel, click](wxMenu* menu, wxButton* button, const wxString& label,
                                       bool always = false) {
        auto id = menu->Append(wxID_ANY, label)->GetId();
        Bind(wxEVT_UPDATE_UI, [panel, button, always](wxUpdateUIEvent& e) {
            e.Enable((always || panel->IsShown()) && button->IsEnabled());
        }, id);
        Bind(wxEVT_MENU, [panel, button, always, click](wxCommandEvent&) {
#ifdef __WXMSW__
            if (always) static_cast<wxNotebook*>(panel->GetParent())->SetSelection(0);
#endif
            if (panel->IsShown()) click(button);
        }, id);
    };
    auto* file = new wxMenu;
    action(file, choose, wxS("フォルダーを開く…\tCtrl+O"), true);
    file->Append(wxID_FIND, wxS("キャラクターを検索\tCtrl+F"));
    Bind(wxEVT_MENU, [this, tabs](wxCommandEvent&) {
        if (tabs) tabs->SetSelection(0);
        search->SetFocus();
        search->SelectAll();
    }, wxID_FIND);
    file->Append(wxID_REFRESH, wxS("再読み込み\tCtrl+R"));
    Bind(wxEVT_MENU, [panel, refresh, click](wxCommandEvent& e) {
        if (panel->IsShown()) click(refresh);
        else e.Skip();
    }, wxID_REFRESH);
    file->AppendSeparator();
    file->Append(wxID_EXIT, wxS("終了"));
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Close(); }, wxID_EXIT);
    menus->Append(file, wxS("ファイル(&F)"));

    auto* characters = new wxMenu;
    action(characters, create, wxS("新規作成…\tCtrl+N"), true);
    action(characters, editButton, wxS("編集…"));
    action(characters, copyCharacter, wxS("複製…"));
    characters->AppendSeparator();
    action(characters, deleteCharacter, wxS("削除…"));
    menus->Append(characters, wxS("キャラクター(&C)"));
    auto* styles = new wxMenu;
    action(styles, newStyle, wxS("新規作成…"));
    action(styles, copyStyle, wxS("複製…"));
    action(styles, deleteStyle, wxS("削除…"));
    styles->AppendSeparator();
    action(styles, preview->play, wxS("読み上げ\tF5"));
    action(styles, preview->stop, wxS("停止"));
    styles->AppendSeparator();
    action(styles, voiceButton, voiceButton->GetLabel());
    action(styles, prosodyButton, prosodyButton->GetLabel());
    menus->Append(styles, wxS("話し方(&V)"));

    Bind(wxEVT_CHAR_HOOK, [this, click, panel](wxKeyEvent& e) {
        if (e.GetModifiers() == wxMOD_NONE) {
            if (e.GetKeyCode() == WXK_ESCAPE && preview->Running()) {
                preview->Stop();
                return;
            }
            if (e.GetKeyCode() == WXK_F5) {
                if (e.IsAutoRepeat()) return;
                if (panel->IsShown()) preview->Play();
                else {
                    wxCommandEvent refresh(wxEVT_MENU, wxID_REFRESH);
                    ProcessWindowEvent(refresh);
                }
                return;
            }
        }
        const bool character = characterList->HasFocus();
        const int key = e.GetKeyCode();
        if (e.GetModifiers() != wxMOD_NONE || (!character && !voiceList->HasFocus()) ||
            (key != WXK_F2 && key != WXK_DELETE)) {
            e.Skip();
            return;
        }
        if (e.IsAutoRepeat()) return;
        if (key == WXK_F2) click(character ? editButton : voiceButton);
        else click(character ? deleteCharacter : deleteStyle);
    });
#ifdef __WXMSW__
    tabs->Bind(wxEVT_NOTEBOOK_PAGE_CHANGING, [this](wxBookCtrlEvent& e) {
        if (e.GetOldSelection() == 0) preview->Stop();
        e.Skip();
    });
    AddPackagePages(tabs, this, menus);
#endif
    nesora::app::AddHelp(this, menus, ui::App::Manager,
        wxS("Ctrl+O で voices を含むフォルダーを開きます。Ctrl+N でキャラクターを作成できます。\n")
        wxS("Ctrl+F で名前や読みを検索し、Esc で検索を解除します。\n")
        wxS("F2 でキャラクターを編集、または話し方を声制作器で開きます。\n")
        wxS("Delete で選択した項目の削除を確認します。Ctrl+R で一覧を再読み込みします。\n")
        wxS("キャラクタータブでは F5 または試聴欄の Enter で読み上げ、Esc で停止します。\n")
        wxS("他のタブでは F5 でも一覧を再読み込みできます。"));
    SetMenuBar(menus);
    feedback::Info(this, wxS("voices フォルダーのある音諳本体のフォルダーを選んでください。"));
    nesora::Preferences prefs("manager.json");
    prefs.Restore(this, wxSize(960, 600));
    Bind(wxEVT_CLOSE_WINDOW, [this, prefs, tabs](wxCloseEvent& event) {
        preview->Stop();
        nlohmann::json data = nlohmann::json::object();
        if (tabs) data["tab"] = tabs->GetSelection();
        const int index = SelectedIndex();
        if (index != wxNOT_FOUND && !catalog.characters[index].duplicateId) {
            data["characterId"] = catalog.characters[index].id;
            if (const auto* voice = SelectedVoice(); voice && !voice->duplicateId)
                data["voiceId"] = voice->id;
        }
        prefs.Save(this, std::move(data));
        event.Skip();
    });

    choose->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ChooseFolder(); });
    search->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { FilterCharacters(); });
    search->Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
        if (event.GetKeyCode() == WXK_ESCAPE && !preview->Running() && !search->IsEmpty()) search->Clear();
        else if (event.GetKeyCode() == WXK_DOWN && SelectedIndex() != wxNOT_FOUND) characterList->SetFocus();
        else event.Skip();
    });
    characterList->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { ShowCharacter(); });
    voiceButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OpenEditor(false); });
    prosodyButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OpenEditor(true); });
    ShowSelection();
    voiceList->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { ShowSelection(); });

    const auto root = GetInstallationRoot();
    if (root.empty())
    {
        feedback::Info(this, wxS("配置場所が不明です。「フォルダーを開く」で音諳の場所を選んでください。"));
        return;
    }
    currentFolder = root;
    folderLabel->SetLabelText(root);
    folderLabel->SetToolTip(root);
    if (wxDirExists(wxFileName(root, wxS("voices")).GetFullPath()))
        LoadFolder(root);
    else
        feedback::Info(this, wxS("キャラクター欄の「作成」で voices と最初の声を作成できます。"));

    const auto characterId = prefs.Text("characterId");
    const auto voiceId = prefs.Text("voiceId");
    if (!characterId.empty()) {
        for (size_t i = 0; i < catalog.characters.size(); ++i) {
            const auto& character = catalog.characters[i];
            if (character.id != characterId || character.duplicateId) continue;
            characterList->SelectIndex(int(i));
            ShowCharacter();
            for (size_t j = 0; !voiceId.empty() && j < character.voices.size(); ++j) {
                if (character.voices[j].id == voiceId && !character.voices[j].duplicateId) {
                    voiceList->SetSelection(int(j));
                    ShowSelection();
                    break;
                }
            }
            break;
        }
    }
    if (tabs) prefs.SelectTab(tabs);
    if (wxDirExists(wxFileName(root, wxS("voices")).GetFullPath()) && !SaveInstallationRoot(root))
        feedback::Info(this, wxS("本体の場所を保存できません。設定フォルダーの書き込み権限を確認してください。"));
}

void NesoraVoiceManagerFrame::ChooseFolder()
{
    wxDirDialog dialog(this, wxS("音諳本体のフォルダーを選んでください"), currentFolder,
                       wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK)
        LoadFolder(dialog.GetPath());
}

bool NesoraVoiceManagerFrame::LoadFolder(const wxString& folder)
{
    try
    {
        catalog = ReadVoiceCatalog(std::filesystem::u8path(folder.utf8_string()));
    }
    catch (const std::exception& e)
    {
        feedback::Error(this, wxS("声の一覧を読み込めません"), wxS("voices フォルダーを開けません。"),
                        wxS("voices のあるフォルダーを選び、読み取り権限を確認してください。"),
                        folder + "\n" + wxString::FromUTF8(e.what()));
        return false;
    }
    if (folder != currentFolder) search->ChangeValue({});
    currentFolder = folder;
    folderLabel->SetLabelText(folder);
    folderLabel->SetToolTip(folder);
    characterList->Reset();
    profile->ResetArt();
    FilterCharacters();
    size_t count = 0;
    for (const auto& character : catalog.characters) count += character.voices.size();
    feedback::Context(this, wxString::Format(wxS("キャラクター %zu 件　話し方 %zu 件"), catalog.characters.size(), count));
    feedback::Info(this, catalog.unreadable ?
        wxString::Format(wxS("%zu 件を読み込めません。ファイルの形式と権限を確認してください。"), catalog.unreadable) :
        wxString(wxS("キャラクターと話し方の一覧を読み込みました。")));
    return true;
}

int NesoraVoiceManagerFrame::SelectedIndex() const
{
    return characterList->SelectedIndex();
}

void NesoraVoiceManagerFrame::FilterCharacters()
{
    search->ShowCancelButton(!search->IsEmpty());
    const auto previous = SelectedIndex();
    characterList->Filter(search->GetValue(), previous);
    const auto total = catalog.characters.size(), matches = characterList->GetItemCount();
    characterCount->SetLabelText(matches == total ? wxString(wxS("キャラクター")) :
        wxString::Format(wxS("キャラクター　%zu / %zu 件"), matches, total));
    if (previous == wxNOT_FOUND || previous != SelectedIndex()) ShowCharacter();
    characterCount->GetParent()->Layout();
}

bool NesoraVoiceManagerFrame::ReloadSelection(const fs::path& character, const fs::path& style)
{
    if (!LoadFolder(currentFolder)) return false;
    for (size_t i = 0; i < catalog.characters.size(); ++i) {
        const auto& item = catalog.characters[i];
        if (item.folder != character) continue;
        // A rename or creation can put the target outside the current results.
        if (!characterList->SelectIndex(static_cast<int>(i))) {
            search->ChangeValue({});
            FilterCharacters();
            characterList->SelectIndex(static_cast<int>(i));
        }
        ShowCharacter();
        for (size_t j = 0; j < item.voices.size(); ++j) {
            if (item.voices[j].folder == style) {
                voiceList->SetSelection(static_cast<int>(j));
                ShowSelection();
                break;
            }
        }
        return true;
    }
    return false;
}

void NesoraVoiceManagerFrame::ShowCharacter()
{
    voiceList->Clear();
    const int index = SelectedIndex();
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
    const int character = SelectedIndex(), voice = voiceList->GetSelection();
    if (character == wxNOT_FOUND || voice == wxNOT_FOUND) return nullptr;
    return &catalog.characters[character].voices[voice];
}

void NesoraVoiceManagerFrame::ShowSelection()
{
    const auto* voice = SelectedVoice();
    const bool supported = voice && voice->format != VoiceInfo::Format::Unsupported;
    const bool hasCharacter = SelectedIndex() != wxNOT_FOUND;
    for (auto* button : {editButton, copyCharacter, deleteCharacter, newStyle}) button->Enable(hasCharacter);
    copyStyle->Enable(supported);
    const bool last = voice && catalog.characters[SelectedIndex()].voices.size() == 1;
    deleteStyle->Enable(supported && !last);
    deleteStyle->SetToolTip(last ? wxS("最後の話し方は削除できません。先に別の話し方を作成してください。")
                                 : wxS("選択した話し方を削除し、データを退避します。"));
    voiceButton->Enable(supported);
    prosodyButton->Enable(supported);
    preview->Select(supported ? voice : nullptr);
    profile->UpdateProfile(hasCharacter ? &catalog.characters[SelectedIndex()] : nullptr,
                           voice, !search->IsEmpty());
}

void NesoraVoiceManagerFrame::OpenEditor(bool prosody)
{
    const auto* voice = SelectedVoice();
    if (!voice) return;
    const auto folder = wxString::FromUTF8(voice->folder.u8string());
    if (!wxFileExists(wxFileName(folder, "voice.json").GetFullPath())) {
        feedback::Error(this, wxS("声を開けません"), wxS("選んだ話し方の voice.json が見つかりません。"),
                        wxS("ファイルの場所を確認し、Ctrl+R で一覧を再読み込みしてください。"), folder);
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
    const wxString maker = prosody ? wxS("韻律制作器") : wxS("声制作器");
    const auto pid = [&] {
        wxLogNull quiet;
        return wxExecute(args, wxEXEC_ASYNC);
    }();
    if (pid <= 0) {
        feedback::Error(this, maker + wxS("を起動できません"), wxS("実行ファイルを開けませんでした。"),
                        wxS("実行ファイルの場所と権限を確認し、必要なら制作器を修復してください。"), editor);
        editor.clear();
    } else {
        feedback::Info(this, maker + wxS("を起動しました。"));
    }
}
