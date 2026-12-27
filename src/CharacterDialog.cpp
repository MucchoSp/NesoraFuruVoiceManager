#include "NesoraVoiceManager.h"
#include "CharacterStore.h"
#include <wx/notebook.h>
#include <wx/filedlg.h>
#include <wx/textdlg.h>
#include <algorithm>

namespace fs = std::filesystem;
using Json = CharacterStore::Json;

namespace {
wxString From(const std::string& text) { return wxString::FromUTF8(text); }

template<class Exists>
wxString AskName(wxWindow* parent, const wxString& prompt, const wxString& title,
                 const wxString& base, bool duplicate, Exists exists)
{
    auto value = base;
    for (int i = 2; exists(value); ++i) value = base + wxString::Format(" %d", i);
    wxTextEntryDialog dialog(parent, prompt, title, value);
    dialog.FindWindow(wxID_OK)->SetLabel(duplicate ? wxS("複製") : wxS("作成"));
    dialog.FindWindow(wxID_CANCEL)->SetLabel(wxS("キャンセル"));
    while (dialog.ShowModal() == wxID_OK) {
        value = dialog.GetValue().Trim().Trim(false);
        if (!value.empty() && !exists(value)) return value;
        wxMessageBox(value.empty() ? wxS("名前を入力してください。") : wxS("同じ名前が使われています。"),
                     wxS("名前の確認"), wxOK | wxICON_INFORMATION, parent);
    }
    return {};
}

bool ConfirmRemoval(wxDialog& dialog)
{
    const auto gap = dialog.FromDIP(12);
    auto* layout = dialog.GetSizer();
    auto* buttons = dialog.CreateStdDialogButtonSizer(wxOK | wxCANCEL);
    dialog.FindWindow(wxID_OK)->SetLabel(wxS("削除"));
    auto* cancel = static_cast<wxButton*>(dialog.FindWindow(wxID_CANCEL));
    cancel->SetLabel(wxS("キャンセル"));
    cancel->SetDefault();
    cancel->SetFocus();
    layout->Add(buttons, 0, wxEXPAND | wxALL, gap);
    dialog.Fit();
    dialog.CentreOnParent();
    return dialog.ShowModal() == wxID_OK;
}

void Report(wxWindow* owner, const std::exception& e, const wxString& title = wxS("キャラクターを保存できません"))
{
    wxString message = From(e.what());
    if (dynamic_cast<const fs::filesystem_error*>(&e) || message.empty())
        message = wxS("フォルダーとファイルの読み書き権限、空き容量を確認してください。");
    wxMessageBox(message, title, wxOK | wxICON_ERROR, owner);
}
}

void NesoraVoiceManagerFrame::EditCharacter(bool create)
{
    const int index = characterList->GetSelection();
    if ((!create && index == wxNOT_FOUND) || currentFolder.empty()) return;
    const Character* existing = create ? nullptr : &catalog.characters[index];
    const auto root = fs::u8path(currentFolder.utf8_string());
    try {
        CharacterStore store(root, existing);
        auto& info = store.profile;
        wxDialog dialog(this, wxID_ANY, create ? wxS("キャラクターの新規作成") : wxS("キャラクターの編集"),
                        wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
        auto* layout = new wxBoxSizer(wxVERTICAL);
        const int gap = FromDIP(10);
        auto* tabs = new wxNotebook(&dialog, wxID_ANY);
        layout->Add(tabs, 1, wxEXPAND | wxALL, gap);
        wxPanel* page;
        wxFlexGridSizer* grid;
        auto section = [&](const wxString& label, const wxString& hint) {
            page = new wxPanel(tabs);
            auto* box = new wxBoxSizer(wxVERTICAL);
            grid = new wxFlexGridSizer(2, gap, gap);
            grid->AddGrowableCol(1);
            box->Add(grid, 1, wxEXPAND | wxALL, gap);
            box->Add(new wxStaticText(page, wxID_ANY, hint), 0, wxALL, gap);
            page->SetSizer(box);
            tabs->AddPage(page, label);
        };
        auto caption = [&](const wxString& label) {
            grid->Add(new wxStaticText(page, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
        };
        auto field = [&](const wxString& label, const std::string& value, long flags = 0) {
            caption(label);
            auto* input = new wxTextCtrl(page, wxID_ANY, From(value), wxDefaultPosition,
                FromDIP(wxSize(335, flags & wxTE_MULTILINE ? 80 : -1)), flags);
            grid->Add(input, 1, wxEXPAND);
            return input;
        };
        section(wxS("基本情報"), create ? wxS("音諳ふるを元に、通常の声と初期設定の韻律を作成します。")
                                       : wxS("声と韻律の内容は各制作器で編集できます。"));
        auto* name = field(wxS("名前（必須）"), info.value("name", ""));
        auto* reading = field(wxS("読み"), info.value("reading", ""));
        auto* author = field(wxS("作者"), info.value("author", ""));
        auto* version = field(wxS("バージョン"), info.value("version", ""));
        auto* copyright = field(wxS("著作権表記"), info.value("copyright", ""));
        auto* summary = field(wxS("説明"), info.value("description", ""), wxTE_MULTILINE);
        grid->AddGrowableRow(5);
        caption(wxS("既定の話し方"));
        auto* choice = new wxChoice(page, wxID_ANY);
        std::vector<std::string> ids;
        if (create) {
            choice->Append(wxS("通常"));
            ids.push_back(info.at("defaultVoiceId").get<std::string>());
        } else {
            for (const auto& item : existing->voices) {
                if (!item.CanBeDefault()) continue;
                choice->Append(From(item.Label()) +
                               wxS("　（") + From(item.folder.filename().u8string()) + wxS("）"));
                ids.push_back(item.id);
            }
        }
        if (ids.empty()) choice->Append(wxS("選択できる声がありません"));
        choice->SetSelection(0);
        choice->Enable(ids.size() > 1);
        grid->Add(choice, 0, wxEXPAND);
        field(wxS("キャラクター ID"), info.value("ID", ""), wxTE_READONLY);

        section(wxS("プロフィールと画像"), wxS("画像は保存時に resources にコピーします。\n解除後も元のファイルは残ります。"));
        auto& detail = info.at("profile");
        auto* age = field(wxS("年齢"), detail.contains("age") ? detail.at("age").dump() : "");
        auto& color = detail.at("color");
        auto* primary = field(wxS("メインカラー"), color.value("primary", ""));
        auto* secondary = field(wxS("サブカラー"), color.value("secondary", ""));
        auto* accent = field(wxS("アクセント色"), color.value("accent", ""));
        for (auto input : {primary, secondary, accent}) input->SetHint("#RRGGBB");
        auto* parentId = field(wxS("派生元の ID"), info.value("parentCharacterId", ""));
        auto* parentName = field(wxS("派生元の名前"), info.value("parentCharacterName", ""));
        auto asset = [&](const wxString& label, std::string key) {
            caption(label);
            auto* row = new wxBoxSizer(wxHORIZONTAL);
            auto* path = new wxTextCtrl(page, wxID_ANY, From(info.at("resources").value(key, "")),
                                        wxDefaultPosition, wxDefaultSize, wxTE_READONLY);
            auto* browse = new wxButton(page, wxID_ANY, wxS("選択…"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
            auto* clear = new wxButton(page, wxID_ANY, wxS("解除"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
            row->Add(path, 1, wxRIGHT, gap);
            row->Add(browse, 0, wxRIGHT, gap / 2);
            row->Add(clear);
            grid->Add(row, 0, wxEXPAND);
            browse->Bind(wxEVT_BUTTON, [&, key, path](wxCommandEvent&) {
                wxFileDialog pick(&dialog, wxS("画像を選択"), {}, {}, wxS("画像|*.png;*.jpg;*.jpeg"),
                                  wxFD_OPEN | wxFD_FILE_MUST_EXIST);
                if (pick.ShowModal() != wxID_OK) return;
                if (!wxImage(pick.GetPath()).IsOk()) {
                    wxMessageBox(wxS("画像を読み込めません。"), wxS("画像の選択"), wxOK | wxICON_ERROR, &dialog);
                    return;
                }
                store.images[key] = fs::u8path(pick.GetPath().utf8_string());
                path->ChangeValue(pick.GetPath());
            });
            clear->Bind(wxEVT_BUTTON, [&, path, key](wxCommandEvent&) {
                store.images[key].clear();
                path->Clear();
            });
        };
        asset(wxS("アイコン"), "icon");
        asset(wxS("立ち絵"), "character");

        auto* buttons = dialog.CreateStdDialogButtonSizer(wxOK | wxCANCEL);
        dialog.FindWindow(wxID_OK)->SetLabel(create ? wxS("作成") : wxS("保存"));
        dialog.FindWindow(wxID_CANCEL)->SetLabel(wxS("キャンセル"));
        layout->Add(buttons, 0, wxEXPAND | wxALL, gap);
        dialog.SetSizerAndFit(layout);
        dialog.CentreOnParent();
        name->SetFocus();
        fs::path saved;
        dialog.Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
            try {
                auto text = [](wxTextCtrl* input) { return input->GetValue().Trim().Trim(false).utf8_string(); };
                info["name"] = text(name);
                info["reading"] = text(reading);
                info["author"] = text(author);
                info["version"] = text(version);
                info["copyright"] = text(copyright);
                info["description"] = summary->GetValue().utf8_string();
                if (!ids.empty()) info["defaultVoiceId"] = ids.at(choice->GetSelection());
                auto optional = [&](Json& object, const char* key, wxTextCtrl* input) {
                    auto value = text(input);
                    if (value.empty()) object.erase(key);
                    else object[key] = value;
                };
                optional(info, "parentCharacterId", parentId);
                optional(info, "parentCharacterName", parentName);
                optional(color, "primary", primary);
                optional(color, "secondary", secondary);
                optional(color, "accent", accent);
                unsigned long number;
                if (text(age).empty()) detail.erase("age");
                else if (age->GetValue().IsNumber() && age->GetValue().ToULong(&number) && !age->GetValue().StartsWith("-"))
                    detail["age"] = number;
                else throw std::runtime_error("年齢は 0 以上の整数で入力してください。");
                saved = store.Save();
                dialog.EndModal(wxID_OK);
            } catch (const std::exception& e) { Report(&dialog, e); }
        }, wxID_OK);
        if (dialog.ShowModal() != wxID_OK) return;
        ReloadSelection(saved);
    } catch (const std::exception& e) { Report(this, e); }
}

void NesoraVoiceManagerFrame::ReloadSelection(const fs::path& character, const fs::path& style)
{
    LoadFolder(currentFolder);
    for (size_t i = 0; i < catalog.characters.size(); ++i) {
        const auto& item = catalog.characters[i];
        if (item.folder != character) continue;
        characterList->SetSelection(static_cast<int>(i));
        ShowCharacter();
        for (size_t j = 0; j < item.voices.size(); ++j) {
            if (item.voices[j].folder == style) {
                voiceList->SetSelection(static_cast<int>(j));
                ShowSelection();
                break;
            }
        }
        break;
    }
}

void NesoraVoiceManagerFrame::DuplicateCharacter()
{
    const auto index = characterList->GetSelection();
    if (index == wxNOT_FOUND) return;
    const auto& character = catalog.characters.at(index);
    try {
        CharacterStore store(fs::u8path(currentFolder.utf8_string()), &character);
        auto exists = [&](const wxString& name) {
            return std::any_of(catalog.characters.begin(), catalog.characters.end(),
                [&](const Character& item) { return From(item.name) == name; });
        };
        const auto prompt = wxS("「") + From(character.name) + wxS("」の複製先の名前を入力してください。\n") +
            wxString::Format(wxS("保存済みの話し方 %zu 件と画像、その他のファイルを複製します。"), character.voices.size());
        const auto name = AskName(this, prompt, wxS("キャラクターの複製"),
                                  From(character.name) + wxS(" のコピー"), true, exists);
        if (name.empty()) return;
        wxBusyCursor busy;
        const auto path = store.DuplicateCharacter(name.utf8_string());
        ReloadSelection(path);
    } catch (const std::exception& e) { Report(this, e, wxS("キャラクターを複製できません")); }
}

void NesoraVoiceManagerFrame::DeleteCharacter()
{
    const auto index = characterList->GetSelection();
    if (index == wxNOT_FOUND) return;
    const auto& character = catalog.characters.at(index);
    try {
        CharacterStore store(fs::u8path(currentFolder.utf8_string()), &character);
        wxDialog dialog(this, wxID_ANY, wxS("キャラクターの削除"));
        auto* layout = new wxBoxSizer(wxVERTICAL);
        dialog.SetSizer(layout);
        auto* message = new wxStaticText(&dialog, wxID_ANY, {});
        message->SetLabelText(wxS("「") + From(character.name) + wxS("」を削除しますか？\n\n") +
            wxString::Format(wxS("話し方 %zu 件、画像、その他のファイルを含むフォルダー全体を\n"), character.voices.size()) +
            wxS("本体フォルダーの .deleted-characters に退避します。\n\n対象フォルダー　") +
            From(character.folder.filename().u8string()));
        message->Wrap(FromDIP(440));
        layout->Add(message, 0, wxLEFT | wxTOP | wxRIGHT, FromDIP(12));
        if (!ConfirmRemoval(dialog)) return;
        const auto backup = store.RemoveCharacter();
        LoadFolder(currentFolder);
        if (!catalog.characters.empty()) {
            characterList->SetSelection((std::min)(index, static_cast<int>(catalog.characters.size()) - 1));
            ShowCharacter();
        }
        SetStatusText(wxS("退避先　") + From(backup.u8string()));
    } catch (const std::exception& e) { Report(this, e, wxS("キャラクターを削除できません")); }
}

void NesoraVoiceManagerFrame::AddStyle(bool duplicate)
{
    const auto* selected = SelectedVoice();
    if (!selected) return;
    const auto& character = catalog.characters.at(characterList->GetSelection());
    const auto folder = character.folder;
    try {
        CharacterStore store(fs::u8path(currentFolder.utf8_string()), &character);
        auto prompt = From(character.name) + wxS(" に追加する話し方の名前を入力してください。\n");
        prompt += duplicate ? wxS("「") + From(selected->Label()) + wxS("」の保存済みの声と韻律を複製します。")
                            : wxString(wxS("音諳ふるの声と初期設定の韻律を使います。"));
        const auto base = duplicate ? From(selected->Label()) + wxS(" のコピー") : wxString(wxS("新しい話し方"));
        auto exists = [&](const wxString& name) {
            return std::any_of(character.voices.begin(), character.voices.end(),
                               [&](const VoiceInfo& item) { return name == From(item.Label()); });
        };
        const auto value = AskName(this, prompt, duplicate ? wxS("話し方の複製") : wxS("話し方の新規作成"),
                                   base, duplicate, exists);
        if (value.empty()) return;
        const auto path = store.AddStyle(value.utf8_string(), duplicate ? selected : nullptr);
        ReloadSelection(folder, path);
    } catch (const std::exception& e) { Report(this, e, wxS("話し方を追加できません")); }
}

void NesoraVoiceManagerFrame::DeleteStyle()
{
    const auto* selected = SelectedVoice();
    if (!selected) return;
    const auto& character = catalog.characters.at(characterList->GetSelection());
    if (character.voices.size() <= 1) return;
    const auto folder = character.folder;
    try {
        CharacterStore store(fs::u8path(currentFolder.utf8_string()), &character);
        wxDialog dialog(this, wxID_ANY, wxS("話し方の削除"));
        const int gap = FromDIP(12);
        auto* layout = new wxBoxSizer(wxVERTICAL);
        dialog.SetSizer(layout);
        auto line = [&](const wxString& text) {
            auto* label = new wxStaticText(&dialog, wxID_ANY, {});
            label->SetLabelText(text);
            label->Wrap(FromDIP(440));
            layout->Add(label, 0, wxLEFT | wxTOP | wxRIGHT, gap);
        };
        line(From(character.name) + wxS(" の「") + From(selected->Label()) + wxS("」を削除しますか？"));
        line(wxS("対象フォルダー　") + From(selected->folder.filename().u8string()));
        line(wxS("データは本体フォルダーの .deleted-styles に退避します。"));
        wxChoice* choice = nullptr;
        std::vector<std::string> ids;
        if (!selected->id.empty() && selected->id == character.defaultVoiceId) {
            line(wxS("代わりに既定にする話し方"));
            choice = new wxChoice(&dialog, wxID_ANY);
            for (const auto& other : character.voices) {
                if (other.folder == selected->folder || !other.CanBeDefault()) continue;
                choice->Append(From(other.Label()) + wxS("　（") + From(other.folder.filename().u8string()) + wxS("）"));
                ids.push_back(other.id);
            }
            if (ids.empty()) throw std::runtime_error("代わりに既定にできる話し方がありません。先に別の話し方を作成してください。");
            choice->SetSelection(0);
            layout->Add(choice, 0, wxEXPAND | wxLEFT | wxTOP | wxRIGHT, gap);
        }
        if (!ConfirmRemoval(dialog)) return;
        const auto backup = store.RemoveStyle(*selected, choice ? ids.at(choice->GetSelection()) : std::string{});
        ReloadSelection(folder);
        SetStatusText(wxS("退避先　") + From(backup.u8string()));
    } catch (const std::exception& e) { Report(this, e, wxS("話し方を削除できません")); }
}
