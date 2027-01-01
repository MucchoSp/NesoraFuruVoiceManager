// SPDX-License-Identifier: MIT
#include "NesoraVoiceManager.h"
#include "CharacterArchive.h"
#include <NesoraDialogs.h>
#include <NesoraTheme.h>
#include <wx/display.h>
#include <wx/filedlg.h>
#include <wx/stdpaths.h>
#include <shellapi.h>
#include <shlobj.h>

namespace fs = std::filesystem;
namespace ui = nesora::theme;
namespace feedback = nesora::feedback;
namespace dialogs = nesora::dialogs;
namespace {
wxString Text(const std::string& s) { return wxString::FromUTF8(s); }

void RegisterVoiceType()
{
    // Register only as a per-user candidate. Windows owns the user's default choice.
    const std::wstring executable = wxStandardPaths::Get().GetExecutablePath().ToStdWstring();
    auto set = [](const std::wstring& subkey, const wchar_t* name, const std::wstring& value) {
        HKEY key{};
        if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
            throw std::runtime_error("Windows に関連付けの登録先を作成できません。");
        const auto status = RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                                          static_cast<DWORD>((value.size()+1) * sizeof(wchar_t)));
        RegCloseKey(key);
        if (status != ERROR_SUCCESS)
            throw std::runtime_error("Windows に .nsvoice の関連付け候補を登録できません。");
    };
    const std::wstring prog = L"Software\\Classes\\NesoraFuru.Character";
    set(prog, nullptr, L"音諳 キャラクター");
    set(prog + L"\\DefaultIcon", nullptr, L"\"" + executable + L"\",0");
    set(prog + L"\\shell\\open\\command", nullptr, L"\"" + executable + L"\" \"%1\"");
    set(L"Software\\Classes\\.nsvoice\\OpenWithProgids", L"NesoraFuru.Character", L"");
    const std::wstring caps = L"Software\\Nesora\\VoiceManager\\Capabilities";
    set(caps, L"ApplicationName", L"音諳零号機四型 ボイスマネージャー");
    set(caps, L"ApplicationDescription", L"音諳用キャラクターの確認と追加");
    set(caps + L"\\FileAssociations", L".nsvoice", L"NesoraFuru.Character");
    set(L"Software\\RegisteredApplications", L"NesoraFuruVoiceManager", caps);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

bool Review(wxWindow* parent, const characters::Archive& archive, const wxString& target, bool adding)
{
    wxDialog dialog(parent, wxID_ANY, adding ? wxS("キャラクターの追加") : wxS("配布用 ZIP の作成"),
                    wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX);
    ui::Page(&dialog);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    const int gap = dialog.FromDIP(ui::gap);
    layout->Add(ui::Header(&dialog, adding ? wxS("追加する内容の確認") : wxS("配布する内容の確認")), 0, wxEXPAND | wxBOTTOM, gap);
    auto* title = ui::Label(&dialog, {}, ui::Type::Section, wxST_ELLIPSIZE_END);
    title->SetLabelText(Text(archive.name) + wxS("　") + Text(archive.version));
    layout->Add(title, 0, wxEXPAND | wxBOTTOM, gap);
    auto* list = new wxChoice(&dialog, wxID_ANY);
    list->SetName(wxS("収録内容と文書"));
    list->Append(wxS("概要とファイル一覧"));
    auto readable = archive.documents;
    if (!adding) {
        for (const auto& [name, data] : archive.Files())
            if (fs::u8path(name).extension() == ".json") readable.push_back(name);
    }
    for (const auto& name : readable) list->Append(Text(name));
    list->SetSelection(0);
    list->SetMinSize(dialog.FromDIP(wxSize(200,-1)));
    layout->Add(list, 0, wxEXPAND | wxBOTTOM, gap);
    wxString summary = wxS("作者　") + (archive.author.empty() ? wxString(wxS("未設定")) : Text(archive.author))
        + wxS("\n") + (adding ? wxS("追加先　") : wxS("収録フォルダー　")) + target;
    if (!archive.contacts.empty()) {
        summary = wxS("連絡先の可能性があります。公開用の情報か確認してください。\n") + summary;
        for (const auto& file : archive.contacts) summary += wxS("\n・") + Text(file);
    }
    if (!archive.cleanedImages.empty()) {
        summary += wxS("\n\n配布用コピーから画像の付加情報を除去しました。\n");
        for (const auto& image : archive.cleanedImages) summary += Text(image) + "\n";
        summary += wxS("画像の向きと必要なクレジットの記載をご確認ください。\n");
    }
    if (!adding) {
        summary += wxS("\n\n公開される情報\n");
        for (const auto& line : archive.review) summary += Text(line) + "\n";
    }
    summary += wxS("\n\n話し方\n");
    for (const auto& style : archive.styles) summary += wxS("・") + Text(style) + "\n";
    if (!archive.warnings.empty()) summary += wxS("\n利用条件\n");
    for (const auto& warning : archive.warnings) summary += Text(warning) + "\n";
    summary += wxString::Format(wxS("\n収録ファイル　%zu 件\n"), archive.Files().size());
    for (const auto& item : archive.Files()) summary += Text(item.first) + "\n";
    auto* body = new wxTextCtrl(&dialog, wxID_ANY, summary, wxDefaultPosition, wxDefaultSize,
                                wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP);
    ui::Paint(body, ui::Surface::Content);
    layout->Add(body, 1, wxEXPAND | wxBOTTOM, gap);
    list->Bind(wxEVT_CHOICE, [&](wxCommandEvent&) {
        const int i = list->GetSelection();
        wxString text = summary;
        if (i > 0) {
            text = Text(archive.Files().at(readable.at(i-1)));
            if (text.StartsWith(wxString(wxUniChar(0xfeff)))) text = text.Mid(1);
            text.Replace("\r\n", "\n");
        }
        body->ChangeValue(text);
        body->SetInsertionPoint(0);
        body->ShowPosition(0);
    });
    auto* hint = ui::Label(&dialog, adding ? wxS("配布元と利用条件を確認してください。既存データは上書きしません。")
        : wxS("全話し方を収録します。上の一覧で文書・JSON を開き、連絡先やメモをご確認ください。"), ui::Type::Note);
    layout->Add(hint, 0, wxEXPAND | wxBOTTOM, gap);
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->AddStretchSpacer();
    auto* proceed = ui::Button(&dialog, adding ? wxS("追加") : wxS("保存先を選択…"), wxID_OK);
    if (!adding) {
        auto* checked = new wxCheckBox(&dialog, wxID_ANY, wxS("作者名・試聴文・画像・付属文書を公開してよいことを確認しました"));
        layout->Add(checked, 0, wxEXPAND | wxBOTTOM, gap);
        proceed->Disable();
        checked->Bind(wxEVT_CHECKBOX, [proceed](wxCommandEvent& e) { proceed->Enable(e.IsChecked()); });
    }
    buttons->Add(proceed, 0, wxRIGHT, gap);
    auto* cancel = ui::Button(&dialog, wxS("キャンセル"), wxID_CANCEL);
    buttons->Add(cancel);
    layout->Add(buttons, 0, wxEXPAND);
    dialog.SetSizer(ui::Padded(&dialog, layout));
    dialog.SetMinClientSize(layout->GetMinSize() + dialog.FromDIP(wxSize(32, 120)));
    auto size = dialog.FromDIP(wxSize(720, 580));
    size.DecTo(wxDisplay(parent).GetClientArea().GetSize());
    dialog.SetSize(size);
    dialog.CentreOnParent();
    cancel->SetDefault();
    cancel->SetFocus();
    return dialog.ShowModal() == wxID_OK;
}

void Failure(wxWindow* owner, const std::exception& error, bool adding)
{
    const bool io = dynamic_cast<const fs::filesystem_error*>(&error) != nullptr;
    feedback::Error(owner, adding ? wxS("キャラクターを追加できません") : wxS("配布用 ZIP を作成できません"),
        io ? wxS("ファイルまたはフォルダーにアクセスできません。") : Text(error.what()),
        adding ? wxS("配布ファイルと追加先を確認してください。既存のキャラクターはそのままです。")
               : wxS("保存済みのキャラクターと話し方、保存先を確認してください。"),
        io ? Text(error.what()) : wxString{});
}
} // namespace

void NesoraVoiceManagerFrame::ExportCharacter()
{
    const int index = SelectedIndex();
    if (index == wxNOT_FOUND) return;
    try {
        const auto& item = catalog.characters.at(index);
        if (item.duplicateId) throw std::runtime_error("キャラクター ID が重複しています。");
        const auto archive = characters::Archive::Collect(item.folder);
        if (!Review(this, archive, Text(archive.folder), false)) return;
        wxFileDialog save(this, wxS("配布用 ZIP の保存先"), {}, Text(archive.folder),
                          wxS("音諳キャラクター (*.nsvoice)|*.nsvoice|ZIP ファイル (*.zip)|*.zip"), wxFD_SAVE);
        if (save.ShowModal() != wxID_OK) return;
        auto path = fs::u8path(save.GetPath().utf8_string());
        if (path.extension().empty()) path += save.GetFilterIndex() == 1 ? ".zip" : ".nsvoice";
        const bool replace = fs::exists(path);
        if (replace && !dialogs::Overwrite(this, Text(path.u8string()))) return;
        archive.Write(path, replace);
        feedback::Info(this, wxS("配布ファイルを作成しました。　") + Text(path.u8string()));
    } catch (const std::exception& e) { Failure(this, e, false); }
}

void NesoraVoiceManagerFrame::ImportCharacter(const wxString& file)
{
    auto selected = file;
    if (selected.empty()) {
        wxFileDialog open(this, wxS("追加するキャラクターを選択"), {}, {},
                          wxS("音諳キャラクター (*.nsvoice;*.zip)|*.nsvoice;*.zip"), wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (open.ShowModal() != wxID_OK) return;
        selected = open.GetPath();
    }
    try {
        if (currentFolder.empty()) throw std::runtime_error("先に音諳のフォルダーを開いてください。");
        const auto root = fs::u8path(currentFolder.utf8_string());
        const auto archive = characters::Archive::Open(fs::u8path(selected.utf8_string()));
        const auto dest = root / "voices" / fs::u8path(archive.folder);
        if (!Review(this, archive, Text(dest.u8string()), true)) return;
        const auto saved = archive.Install(root);
        if (ReloadSelection(saved)) feedback::Info(this, Text(archive.name) + wxS("を追加しました。"));
    } catch (const std::exception& e) { Failure(this, e, true); }
}

void NesoraVoiceManagerFrame::ConfigureVoiceAssociation()
{
    if (!dialogs::Confirm(this, wxS(".nsvoice の関連付け"),
            wxS("このボイスマネージャーを .nsvoice の候補に登録しますか？"), wxS("登録して設定を開く"),
            wxS("現在のユーザーに登録します。Windows の「既定のアプリ」で .nsvoice に\nこのアプリを選んでください。.zip の関連付けは変更しません。\n移動後は新しい場所から再登録してください。"))) return;
    try {
        RegisterVoiceType();
        const auto result = ShellExecuteW(nullptr, L"open", L"ms-settings:defaultapps?registeredAppUser=NesoraFuruVoiceManager",
                                          nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(result) <= 32)
            dialogs::Notice(this, wxS("関連付け候補を登録しました"),
                            wxS("Windows の設定で「アプリ」→「既定のアプリ」を開き、.nsvoice を検索してください。"));
    } catch (const std::exception& e) {
        feedback::Error(this, wxS("関連付けを登録できません"), Text(e.what()),
                        wxS("マネージャーの「ファイル」→「キャラクターを追加…」からも開けます。"));
    }
}
