#include <NesoraTheme.h>
#include <NesoraFeedback.h>
#include "NesoraVoiceManager.h"
#include "CharacterStore.h"
#include <NesoraDialogs.h>
#include <wx/notebook.h>
#include <wx/filedlg.h>
#include <algorithm>

namespace fs = std::filesystem;
using Json = CharacterStore::Json;
namespace ui = nesora::theme;

namespace {
wxString From(const std::string& text) { return wxString::FromUTF8(text); }

void AddActions(wxDialog& dialog, wxBoxSizer* layout, const wxString& action, bool destructive)
{
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->AddStretchSpacer();
    auto* primary = ui::Button(&dialog, action, wxID_OK);
    auto* cancel = ui::Button(&dialog, wxS("キャンセル"), wxID_CANCEL);
    buttons->Add(primary);
    buttons->Add(cancel, 0, wxLEFT, dialog.FromDIP(ui::gap));
    (destructive ? cancel : primary)->SetDefault();
    if (destructive) cancel->SetFocus();
    layout->Add(buttons, 0, wxEXPAND);
    dialog.SetSizerAndFit(ui::Padded(&dialog, layout));
    dialog.CentreOnParent();
}

template<class Exists>
wxString AskName(wxWindow* parent, const wxString& prompt, const wxString& title,
                 const wxString& base, const wxString& action, Exists exists)
{
    auto value = base;
    for (int i = 2; exists(value); ++i) value = base + wxString::Format(" %d", i);
    wxDialog dialog(parent, wxID_ANY, title);
    auto* layout = nesora::feedback::MessageBody(dialog, wxART_INFORMATION, prompt.BeforeFirst('\n'), prompt.AfterFirst('\n'));
    auto* input = new wxTextCtrl(&dialog, wxID_ANY, value);
    input->SetMinSize(dialog.FromDIP(wxSize(320, -1)));
    layout->Add(input, 0, wxEXPAND | wxBOTTOM, dialog.FromDIP(ui::inset));
    AddActions(dialog, layout, action, false);
    input->SelectAll();
    input->SetFocus();
    while (dialog.ShowModal() == wxID_OK) {
        value = input->GetValue().Trim().Trim(false);
        if (!value.empty() && !exists(value)) return value;
        nesora::feedback::Error(parent, wxS("名前を使用できません"),
            value.empty() ? wxS("名前が入力されていません。") : wxS("同じ名前が使われています。"),
            value.empty() ? wxS("名前を入力してください。") : wxS("別の名前を入力してください。"));
    }
    return {};
}

void Report(wxWindow* owner, const std::exception& e, const wxString& title = wxS("キャラクターを保存できません"))
{
    const auto raw = From(e.what());
    if (dynamic_cast<const fs::filesystem_error*>(&e)) {
        nesora::feedback::Error(owner, title, wxS("ファイルまたはフォルダーにアクセスできません。"),
            wxS("フォルダーとファイルの読み書き権限、空き容量を確認してください。"), raw);
    } else {
        nesora::feedback::Error(owner, title, raw, wxS("入力内容とキャラクターのファイルを確認してください。"));
    }
}
}

void NesoraVoiceManagerFrame::EditCharacter(bool create)
{
    const int index = SelectedIndex();
    if ((!create && index == wxNOT_FOUND) || currentFolder.empty()) return;
    Character selected;
    if (!create) selected = catalog.characters[index];
    const Character* existing = create ? nullptr : &selected;
    const auto root = fs::u8path(currentFolder.utf8_string());
    for (;;) try {
        CharacterStore store(root, existing);
        auto& info = store.profile;
        wxDialog dialog(this, wxID_ANY, create ? wxS("キャラクターの新規作成") : wxS("キャラクターの編集"),
                        wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
        ui::Page(&dialog);
        auto* layout = new wxBoxSizer(wxVERTICAL);
        const int gap = FromDIP(ui::gap), inset = FromDIP(ui::inset), margin = FromDIP(ui::margin);
        auto* tabs = new wxNotebook(&dialog, wxID_ANY);
        tabs->SetFont(ui::Font(ui::Type::Body));
        layout->Add(tabs, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
        wxPanel* page;
        wxFlexGridSizer* grid;
        auto section = [&](const wxString& label, const wxString& hint) {
            page = new wxPanel(tabs);
            ui::Page(page);
            auto* box = new wxBoxSizer(wxVERTICAL);
            grid = new wxFlexGridSizer(2, gap, inset);
            grid->AddGrowableCol(1);
            box->Add(grid, 1, wxEXPAND | wxALL, inset);
            box->Add(ui::Label(page, hint, ui::Type::Note), 0, wxLEFT | wxRIGHT | wxBOTTOM, inset);
            page->SetSizer(box);
            tabs->AddPage(page, label);
        };
        auto caption = [&](const wxString& label) {
            grid->Add(ui::Label(page, label, ui::Type::Section), 0, wxALIGN_CENTER_VERTICAL);
        };
        auto field = [&](const wxString& label, const std::string& value, long flags = 0) {
            caption(label);
            auto* input = new wxTextCtrl(page, wxID_ANY, From(value), wxDefaultPosition,
                FromDIP(wxSize(335, flags & wxTE_MULTILINE ? 80 : -1)), flags);
            if (!(flags & wxTE_READONLY)) ui::Paint(input, ui::Surface::Content);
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
        // The list can predate a default change made in another manager.
        const auto currentDefault = info.value("defaultVoiceId", "");
        const auto match = std::find(ids.begin(), ids.end(), currentDefault);
        if (existing && currentDefault != existing->defaultVoiceId && !currentDefault.empty() && match == ids.end())
            throw std::runtime_error("既定の話し方が変わりました。一覧を再読み込みしてください。");
        choice->SetSelection(match == ids.end() ? 0 : static_cast<int>(match - ids.begin()));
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
            ui::SizeButton(browse);
            ui::SizeButton(clear);
            row->Add(path, 1, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
            row->Add(browse, 0, wxRIGHT, gap);
            row->Add(clear);
            grid->Add(row, 0, wxEXPAND);
            browse->Bind(wxEVT_BUTTON, [&, key, path](wxCommandEvent&) {
                wxFileDialog pick(&dialog, wxS("画像を選択"), {}, {}, wxS("画像|*.png;*.jpg;*.jpeg"),
                                  wxFD_OPEN | wxFD_FILE_MUST_EXIST);
                if (pick.ShowModal() != wxID_OK) return;
                const bool valid = [&] { wxLogNull quiet; return wxImage(pick.GetPath()).IsOk(); }();
                if (!valid) {
                    nesora::feedback::Error(&dialog, wxS("画像を読み込めません"), wxS("画像データを開けませんでした。"),
                        wxS("PNG または JPEG 形式の画像を選んでください。"), pick.GetPath());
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

        section(wxS("利用規約"), wxS("全項目が任意です。共通の規約ファイルは profile.json と同じ場所に置いてください。\n話し方ごとの個別規約は声制作器で設定できます。"));
        nesora::license::CheckTypes(info);
        const auto license = nesora::license::Read(info);
        auto* licenseName = field(wxS("規約名"), license.name);
        auto* licenseVersion = field(wxS("規約のバージョン"), license.version);
        auto* licenseFile = field(wxS("規約ファイル名"), license.file);
        auto* licenseUrl = field(wxS("規約の URL"), license.url);
        licenseFile->SetHint("TERMS-OF-USE.txt");
        licenseUrl->SetHint("https://");

        auto* buttons = dialog.CreateStdDialogButtonSizer(wxOK | wxCANCEL);
        dialog.FindWindow(wxID_OK)->SetLabel(create ? wxS("作成") : wxS("保存"));
        dialog.FindWindow(wxID_CANCEL)->SetLabel(wxS("キャンセル"));
        ui::SizeButton(dialog.FindWindow(wxID_OK));
        ui::SizeButton(dialog.FindWindow(wxID_CANCEL));
        layout->Add(buttons, 0, wxEXPAND | wxALL, margin);
        dialog.SetSizerAndFit(layout);
        if (existing) dialog.SetTitle(wxS("キャラクターの編集 — ") + From(existing->name));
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
                nesora::license::Set(info, "name", text(licenseName));
                nesora::license::Set(info, "version", text(licenseVersion));
                nesora::license::Set(info, "file", text(licenseFile));
                nesora::license::Set(info, "url", text(licenseUrl));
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
                try {
                    saved = store.Save();
                } catch (const CharacterStore::ProfileConflict&) {
                    using namespace nesora::dialogs;
                    const auto file = existing->folder / "profile.json";
                    const auto resolution = ExternalChange(&dialog, From(existing->name) + wxS(" のプロフィール"),
                        From(file.u8string()), wxS("名前を付けて保存すると、編集中のプロフィールと保存済みの話し方を別のキャラクターとして複製します。"));
                    if (resolution == Resolution::Cancel) return;
                    auto latest = ReadVoiceCatalog(root);
                    const auto current = std::find_if(latest.characters.begin(), latest.characters.end(),
                        [&](const Character& item) { return item.folder == existing->folder; });
                    if (current == latest.characters.end())
                        throw std::runtime_error("元のキャラクターが見つかりません。");
                    // Validate the on-disk profile before closing the form.
                    CharacterStore copy(root, &*current);
                    if (resolution == Resolution::Reload) {
                        if (!fs::exists(file)) throw std::runtime_error("profile.json が見つかりません。");
                        selected = *current;
                        dialog.EndModal(wxID_REVERT);
                        return;
                    }
                    if (current->id != existing->id && !current->id.empty())
                        throw std::runtime_error("キャラクターの ID が変わったため、話し方を複製できません。");
                    const auto copyName = AskName(&dialog, wxS("別のキャラクターとして保存する名前を入力してください。"),
                        wxS("名前を付けて保存"), From(info.at("name").get<std::string>()), wxS("保存"),
                        [&](const wxString& value) {
                            return std::any_of(latest.characters.begin(), latest.characters.end(),
                                [&](const Character& item) { return From(item.name) == value; });
                        });
                    if (copyName.empty()) return;
                    copy.profile = info;
                    copy.images = store.images;
                    saved = copy.DuplicateCharacter(copyName.utf8_string());
                }
                dialog.EndModal(wxID_OK);
            } catch (const std::exception& e) { Report(&dialog, e); }
        }, wxID_OK);
        const auto answer = dialog.ShowModal();
        if (answer == wxID_REVERT) {
            ReloadSelection(selected.folder);
            continue;
        }
        if (answer == wxID_OK && ReloadSelection(saved)) {
            const auto i = SelectedIndex();
            if (i != wxNOT_FOUND)
                nesora::feedback::Info(this, From(catalog.characters[i].name) +
                    (create ? wxS("を作成しました。") : wxS("のプロフィールを保存しました。")));
        }
        return;
    } catch (const std::exception& e) { Report(this, e); return; }
}

void NesoraVoiceManagerFrame::DuplicateCharacter()
{
    const auto index = SelectedIndex();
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
                                  From(character.name) + wxS(" のコピー"), wxS("複製"), exists);
        if (name.empty()) return;
        wxBusyCursor busy;
        const auto path = store.DuplicateCharacter(name.utf8_string());
        if (ReloadSelection(path)) nesora::feedback::Info(this, name + wxS("を複製しました。"));
    } catch (const std::exception& e) { Report(this, e, wxS("キャラクターを複製できません")); }
}

void NesoraVoiceManagerFrame::DeleteCharacter()
{
    const auto index = SelectedIndex();
    if (index == wxNOT_FOUND) return;
    const auto& character = catalog.characters.at(index);
    try {
        CharacterStore store(fs::u8path(currentFolder.utf8_string()), &character);
        const auto answer = nesora::dialogs::Message(this, wxS("キャラクターの削除"),
            wxS("「") + From(character.name) + wxS("」を削除しますか？"),
            wxString::Format(wxS("話し方 %zu 件、画像、その他のファイルを含むフォルダー全体を\n"), character.voices.size()) +
            wxS("本体フォルダーの .deleted-characters に退避します。\n\n対象フォルダー　") +
            From(character.folder.filename().u8string()), wxS("削除"), {}, wxICON_WARNING | wxCANCEL_DEFAULT);
        if (answer != wxID_OK) return;
        const auto backup = store.RemoveCharacter();
        if (!LoadFolder(currentFolder)) return;
        nesora::feedback::Info(this, wxS("削除しました。退避先　") + From(backup.u8string()));
    } catch (const std::exception& e) { Report(this, e, wxS("キャラクターを削除できません")); }
}

void NesoraVoiceManagerFrame::AddStyle(bool duplicate)
{
    const auto* selected = SelectedVoice();
    if (!selected) return;
    const auto& character = catalog.characters.at(SelectedIndex());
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
                                   base, duplicate ? wxS("複製") : wxS("作成"), exists);
        if (value.empty()) return;
        const auto path = store.AddStyle(value.utf8_string(), duplicate ? selected : nullptr);
        if (ReloadSelection(folder, path))
            nesora::feedback::Info(this, value + (duplicate ? wxS("を複製しました。") : wxS("を作成しました。")));
    } catch (const std::exception& e) { Report(this, e, wxS("話し方を追加できません")); }
}

void NesoraVoiceManagerFrame::DeleteStyle()
{
    const auto* selected = SelectedVoice();
    if (!selected) return;
    const auto& character = catalog.characters.at(SelectedIndex());
    if (character.voices.size() <= 1) return;
    const auto folder = character.folder;
    try {
        CharacterStore store(fs::u8path(currentFolder.utf8_string()), &character);
        wxDialog dialog(this, wxID_ANY, wxS("話し方の削除"));
        auto* layout = nesora::feedback::MessageBody(dialog, wxART_WARNING,
            From(character.name) + wxS(" の「") + From(selected->Label()) + wxS("」を削除しますか？"),
            wxS("対象フォルダー　") + From(selected->folder.filename().u8string()) +
            wxS("\nデータは本体フォルダーの .deleted-styles に退避します。"));
        wxChoice* choice = nullptr;
        std::vector<std::string> ids;
        if (!selected->id.empty() && selected->id == character.defaultVoiceId) {
            layout->Add(ui::Label(&dialog, wxS("代わりに既定にする話し方"), ui::Type::Body), 0, wxBOTTOM, FromDIP(ui::tight));
            choice = new wxChoice(&dialog, wxID_ANY);
            for (const auto& other : character.voices) {
                if (other.folder == selected->folder || !other.CanBeDefault()) continue;
                choice->Append(From(other.Label()) + wxS("　（") + From(other.folder.filename().u8string()) + wxS("）"));
                ids.push_back(other.id);
            }
            if (ids.empty()) throw std::runtime_error("代わりに既定にできる話し方がありません。先に別の話し方を作成してください。");
            choice->SetSelection(0);
            layout->Add(choice, 0, wxEXPAND | wxBOTTOM, FromDIP(ui::inset));
        }
        AddActions(dialog, layout, wxS("削除"), true);
        if (dialog.ShowModal() != wxID_OK) return;
        const auto backup = store.RemoveStyle(*selected, choice ? ids.at(choice->GetSelection()) : std::string{});
        if (!ReloadSelection(folder)) return;
        nesora::feedback::Info(this, wxS("削除しました。退避先　") + From(backup.u8string()));
    } catch (const std::exception& e) { Report(this, e, wxS("話し方を削除できません")); }
}
