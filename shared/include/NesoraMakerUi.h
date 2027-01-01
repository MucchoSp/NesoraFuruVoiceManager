// SPDX-License-Identifier: MIT
#pragma once
#include "NesoraAppInfo.h"
#include "NesoraFeedback.h"
#include "NesoraPreferences.h"
#include "NesoraMakerSettings.h"
#include "NesoraPreviewStatus.h"
#include "NesoraPreviewWave.h"
#include "NesoraStyle.h"
#include "NesoraTheme.h"
#include <wx/wx.h>
#include <wx/anybutton.h>
#include <wx/textentry.h>
#include <functional>
#include <vector>

namespace nesora::makerui {
inline wxString CharacterName(const std::filesystem::path& folder)
{
    std::error_code ec;
    const auto character = folder.parent_path().parent_path();
    if (folder.parent_path().filename() != "voices" ||
        (character.parent_path().filename() != "voices" &&
         !std::filesystem::exists(character / "profile.json", ec))) return {};
    auto label = styles::Text(styles::Metadata(character / "profile.json"), "name");
    if (label.empty()) label = character.filename().u8string();
    return wxString::FromUTF8(label);
}

inline wxString Title(const wxString& document, bool dirty)
{
    return (dirty ? wxString("* ") : wxString()) + document + wxS(" — ") + wxString::FromUTF8(app::name);
}

inline bool PlayOnSpace(const wxKeyEvent& event, wxButton* play)
{
    if (event.GetKeyCode() != WXK_SPACE || event.GetModifiers() != wxMOD_NONE || !play->IsEnabled())
        return false;
    auto* focus = wxWindow::FindFocus();
    if (!focus || focus == play) return true;
    auto* text = dynamic_cast<wxTextEntryBase*>(focus);
    return !(text && text->IsEditable()) && !dynamic_cast<wxAnyButton*>(focus) &&
           !dynamic_cast<wxCheckBox*>(focus) && !dynamic_cast<wxRadioButton*>(focus) &&
           !dynamic_cast<wxChoice*>(focus) && !dynamic_cast<wxListBox*>(focus);
}

// Use the control's existing event handler to switch texts and update linked previews.
inline void CheckItem(wxMenu* menu, const wxString& label, wxCheckBox* box)
{
    auto* item = menu->AppendCheckItem(wxID_ANY, label);
    wxGetTopLevelParent(box)->Bind(wxEVT_UPDATE_UI, [box](wxUpdateUIEvent& e) {
        e.Enable(box->IsEnabled());
        e.Check(box->IsChecked());
    }, item->GetId());
    menu->Bind(wxEVT_MENU, [box](wxCommandEvent& e) {
        if (!box->IsEnabled()) return;
        box->SetValue(e.IsChecked());
        wxCommandEvent changed(wxEVT_CHECKBOX, box->GetId());
        changed.SetEventObject(box);
        changed.SetInt(box->GetValue());
        box->HandleWindowEvent(changed);
    }, item->GetId());
}

struct Samples {
    wxString text, aques;
};

template<class Json>
Samples VoiceSamples(const Json& voice)
{
    const auto it = voice.find("sampleText");
    if (it == voice.end()) return {};
    return {wxString::FromUTF8(styles::Text(*it, "text")), wxString::FromUTF8(styles::Text(*it, "aques"))};
}

class PreviewControls final : public wxPanel {
public:
    MakerSettings settings;
    std::function<PreviewStatus()> inspect;
    wxChoice* mode;
    wxCheckBox* share;
    wxTextCtrl* input;
    wxButton *play, *stop, *compare;
    wxBoxSizer* actions;
    std::function<void(bool)> listen;
    std::function<void()> cancel;
    std::function<void()> changed;
    std::function<Samples()> samples;

    PreviewControls(wxWindow* parent, backups::Kind kind)
        : wxPanel(parent), settings(kind), refresh_(this)
    {
        theme::Page(this);
        const int gap = FromDIP(theme::gap);
        auto* layout = new wxBoxSizer(wxVERTICAL);
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        auto* heading = theme::Label(this, wxS("試聴"), theme::Type::Section);
        row->Add(heading, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        mode = new wxChoice(this, wxID_ANY);
        mode->Append(wxS("通常文"));
        mode->Append(wxS("AquesTalk 記法"));
        mode->SetSelection(0);
        mode->SetName(wxS("入力形式"));
        row->Add(mode, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        auto* examples = new wxButton(this, wxID_ANY, wxS("例文 ▾"));
        examples->SetToolTip(wxS("例文または話し方に登録された試聴文を選びます。"));
        row->Add(examples, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        share = new wxCheckBox(this, wxID_ANY, wxS("制作器と連携"));
        share->SetMinSize(wxSize(share->GetTextExtent(wxS("制作器と連携（他の窓で使用中）")).x + FromDIP(30), -1));
        share->SetToolTip(wxS("両制作器で同じ話し方を開くと、保存前の声と韻律を組み合わせて試聴できます。"));
#ifdef __WXMSW__
        share->SetValue(true);
#else
        share->Disable();
#endif
        row->Add(share, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        activity_ = theme::Label(this, wxS("試聴中"), theme::Type::Section);
        theme::ShowState(activity_, theme::State::Active);
        row->Add(activity_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        activity_->Hide();
        engine_ = theme::Label(this, wxS("直近の本体　未読み込み"), theme::Type::Note,
                               wxST_ELLIPSIZE_MIDDLE | wxALIGN_RIGHT);
        row->Add(engine_, 1, wxALIGN_CENTER_VERTICAL);
        layout->Add(row, 0, wxEXPAND | wxBOTTOM, gap);
        auto* environment = new wxBoxSizer(wxHORIZONTAL);
        status_ = theme::Label(this, wxS("試聴環境を確認中…"), theme::Type::Note, wxST_ELLIPSIZE_END);
        auto* details = theme::Button(this, wxS("試聴環境…"));
        environment->Add(status_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        environment->Add(details);
        layout->Add(environment, 0, wxEXPAND | wxBOTTOM, gap);
        details->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { CheckEnvironment(true); });
        Bind(wxEVT_TIMER, [this](wxTimerEvent&) { CheckEnvironment(); }, refresh_.GetId());
        wxGetTopLevelParent(this)->Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& e) {
            if (e.GetActive()) ScheduleCheck();
            e.Skip();
        });
        input = new wxTextCtrl(this, wxID_ANY, wxS("こんにちは。音諳です。"), wxDefaultPosition,
                               FromDIP(wxSize(-1, 48)), wxTE_MULTILINE | wxTE_RICH2 | wxTE_PROCESS_ENTER);
        input->SetName(wxS("試聴文"));
        input->SetToolTip(wxS("Enter で読み上げ、Shift+Enter で改行します。"));
        layout->Add(input, 0, wxEXPAND | wxBOTTOM, gap);
        actions = new wxBoxSizer(wxHORIZONTAL);
        auto button = [&](const wxString& label, const wxString& tip) {
            auto* b = new wxButton(this, wxID_ANY, label);
            b->SetToolTip(tip);
            actions->Add(b, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
            return b;
        };
        play = button(wxS("読み上げ"), wxS("編集中の設定で読み上げます（F5 または入力欄の外で Space）。"));
        play->SetFont(GetFont().Bold());
        stop = button(wxS("停止"), wxS("試聴を停止します（Esc）。"));
        compare = button(wxS("保存時の設定で読み上げ"), wxS("変更があるとき、保存時の設定で同じ文を読み上げます（Shift+F5）。"));
        export_ = button(wxS("WAV書き出し…"), wxS("試聴すると、直前の音声を書き出せます。"));
        export_->Disable();
        export_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { wave_.Export(this); });
        theme::Paint(input, theme::Surface::Content);
        for (auto* control : {examples, play, stop, compare, export_}) theme::SizeButton(control);
        stop->Disable();
        if (kind == backups::Kind::Voice) actions->AddStretchSpacer();
        layout->Add(actions, 0, wxEXPAND);
        SetSizer(layout);

        examples->Bind(wxEVT_BUTTON, [this, examples](wxCommandEvent&) { Examples(examples); });
        mode->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
            auto previous = input->GetValue();
            input->SetValue(alternate_);
            alternate_ = previous;
        });
        input->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
            UpdateButtons();
            if (changed) changed();
        });
        input->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent& e) {
            if (wxGetKeyState(WXK_SHIFT)) e.Skip();
            else if (play->IsEnabled()) listen(false);
        });
        play->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { listen(false); });
        compare->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { listen(true); });
        stop->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { cancel(); });
        UpdateButtons();
    }

    void ScheduleCheck() { refresh_.StartOnce(200); }

    void CheckEnvironment(bool show = false)
    {
        refresh_.Stop();
        if (!inspect) return;
        try {
            auto state = inspect();
            const wxString label = (state.ready ? wxS("ファイル確認済み　") : wxS("要確認　")) +
                state.engine + wxS("　｜　") + state.dictionary + wxS("　｜　") + state.voice + wxS("　｜　") + state.rules;
            status_->SetLabelText(label);
            status_->SetToolTip(label + "\n" + state.detail);
            theme::ShowState(status_, state.ready ? theme::State::Success : theme::State::Warning);
            if (show) state.Show(this, share->GetLabel() + (share->IsChecked() ? wxS("") : wxS("（オフ）")),
                                 engine_->GetLabelText());
        } catch (const std::exception& e) {
            status_->SetLabelText(wxS("試聴環境を確認できません"));
            status_->SetToolTip(wxString::FromUTF8(e.what()));
            theme::ShowState(status_, theme::State::Error);
            if (show) feedback::Error(this, status_->GetLabelText(), wxString::FromUTF8(e.what()),
                                      wxS("本体と辞書の場所を確認してください。"));
        }
    }

    void AddSettings(wxFrame* frame, wxMenu* menu, std::function<void()> reset, std::function<bool()> save)
    {
        const auto persist = [frame, save] {
            if (save()) feedback::Info(frame, wxS("制作器の設定を保存しました。"));
            else feedback::Error(frame, wxS("制作器の設定を保存できません"),
                    wxS("変更は今回の起動中だけ有効です。"), wxS("設定ファイルのバージョンや書き込み権限を確認してください。"));
        };
        remember_->GetMenu()->Bind(wxEVT_MENU, [persist](wxCommandEvent&) {
            persist();
        }, remember_->GetId());
        menu->AppendSeparator();
        auto* item = menu->Append(wxID_ANY, wxS("制作器の設定…"));
        menu->Bind(wxEVT_MENU, [this, frame, reset, persist](wxCommandEvent&) {
            if (!settings.Edit(frame, remember_, [&] {
                if (share->IsEnabled()) share->SetValue(true);
                if (mode->GetSelection() == 1) {
                    auto aques = input->GetValue();
                    input->ChangeValue(alternate_);
                    alternate_ = aques;
                    mode->SetSelection(0);
                    UpdateButtons();
                }
                reset();
            })) return;
            persist();
        }, item->GetId());
    }

    void SetDocument(bool ready, bool modified)
    {
        ready_ = ready;
        modified_ = modified;
        UpdateButtons();
    }

    void SetRunning(bool running)
    {
        if (!running) wave_.Stop();
        EnableExport(!running && wave_.Available());
        if (activity_->Show(running)) Layout();
        stop->Enable(running);
        if (menu_) menu_->Enable(stopId_, running);
    }

    bool PlayWave(std::string bytes, PreviewSource source)
    {
        if (!wave_.Play(std::move(bytes), std::move(source))) return false;
        export_->SetToolTip(wxS("直前の試聴音声をそのまま書き出します（Ctrl+Shift+E）。\n") + wave_.Description());
        EnableExport(true);
        return true;
    }

    // Leave a short margin before stopping asynchronous playback and releasing the buffer.
    int PlaybackMs() const { return wave_.DurationMs() + 100; }
    bool PlayingWave() const { return wave_.Playing(); }

    void ClearWave()
    {
        wave_.Clear();
        EnableExport(false);
        export_->SetToolTip(wxS("試聴すると、直前の音声を書き出せます。"));
    }

    void SetEngine(const wxString& version)
    {
        const auto label = wxS("直近の本体　") + version;
        feedback::Context(this, label);
        engine_->SetLabelText(label);
        engine_->SetToolTip(label);
    }

    void Restore(const Preferences& prefs)
    {
        if (share->IsEnabled()) share->SetValue(prefs.Flag("link", true));
        remember_->Check(prefs.Flag("rememberText"));
        const bool aques = prefs.Flag("aques");
        auto normal = input->GetValue();
        if (remember_->IsChecked()) {
            normal = wxString::FromUTF8(prefs.Text("normalText", normal.utf8_string()));
            alternate_ = wxString::FromUTF8(prefs.Text("aquesText", alternate_.utf8_string()));
        }
        if (aques) normal.swap(alternate_);
        mode->SetSelection(aques ? 1 : 0);
        input->ChangeValue(normal);
        UpdateButtons();
    }

    nlohmann::json Settings() const
    {
        const bool aques = mode->GetSelection() == 1;
        nlohmann::json data{{"link", share->IsChecked()}, {"aques", aques}, {"rememberText", remember_->IsChecked()}};
        if (remember_->IsChecked()) {
            const auto current = input->GetValue();
            data["normalText"] = (aques ? alternate_ : current).utf8_string();
            data["aquesText"] = (aques ? current : alternate_).utf8_string();
        }
        return data;
    }

    void AddMenu(wxMenuBar* menus);

private:
    wxMenuItem* remember_;
    wxStaticText *engine_, *activity_, *status_;
    wxTimer refresh_;
    wxString alternate_ = wxS("ア'メガ/フル、アシタモ/フル？");
    wxMenu* menu_ = nullptr;
    int playId_, stopId_, compareId_, exportId_;
    wxButton* export_;
    PreviewWave wave_;
    bool ready_ = false, modified_ = false;

    void EnableExport(bool enabled)
    {
        export_->Enable(enabled);
        if (menu_) menu_->Enable(exportId_, enabled);
    }

    void UpdateButtons()
    {
        const bool enabled = ready_ && !input->GetValue().Trim().Trim(false).empty();
        play->Enable(enabled);
        compare->Enable(enabled && modified_);
        if (menu_) {
            menu_->Enable(playId_, enabled);
            menu_->Enable(compareId_, enabled && modified_);
        }
    }

    void Examples(wxButton* button)
    {
        struct Example { wxString label, value; int format; };
        std::vector<Example> list;
        const auto voice = samples();
        if (!voice.text.empty()) list.push_back({wxS("話し方の試聴文（通常文）"), voice.text, 0});
        if (!voice.aques.empty()) list.push_back({wxS("話し方の試聴文（AquesTalk 記法）"), voice.aques, 1});
        const auto custom = list.size();
        list.insert(list.end(), {
            {wxS("あいさつ"), wxS("こんにちは。音諳です。"), 0},
            {wxS("平叙文"), wxS("明日は雨。"), 0},
            {wxS("疑問文"), wxS("明日は雨？"), 0},
            {wxS("自然下降と休止"), wxS("朝の光が窓から差し込んで、部屋が明るくなりました。"), 0},
            {wxS("アクセント核"), wxS("ハ'シガ、ハシ'ガ、ハシガ。"), 1},
            {wxS("ダウンステップ"), wxS("ア'メガ/ア'メガ/ア'メガ、ア'メガ。"), 1},
            {wxS("長音・促音・撥音"), wxS("ガッコー、ホントー？"), 1},
            {wxS("マイクロプロソディ"), wxS("カガカガ/タダタダ、キギキギ/タンタン。"), 1}
        });
        wxMenu popup;
        for (size_t i = 0; i < list.size(); ++i) {
            if (i && (i == custom || i == custom + 4)) popup.AppendSeparator();
            popup.Append(1000 + static_cast<int>(i), list[i].label);
        }
        const int index = button->GetPopupMenuSelectionFromUser(popup, wxPoint(0, button->GetSize().y)) - 1000;
        if (index < 0 || static_cast<size_t>(index) >= list.size()) return;
        const auto& item = list[index];
        if (mode->GetSelection() != item.format) alternate_ = input->GetValue();
        mode->SetSelection(item.format);
        input->SetValue(item.value);
    }
};

inline void PreviewControls::AddMenu(wxMenuBar* menus)
{
    auto* menu = menu_ = new wxMenu;
    playId_ = menu->Append(wxID_ANY, wxS("読み上げ\tF5"))->GetId();
    compareId_ = menu->Append(wxID_ANY, wxS("保存時の設定で読み上げ\tShift+F5"))->GetId();
    stopId_ = menu->Append(wxID_ANY, wxS("停止\tEsc"))->GetId();
    exportId_ = menu->Append(wxID_ANY, wxS("WAV書き出し…\tCtrl+Shift+E"))->GetId();
    menu->Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        if (export_->IsEnabled()) wave_.Export(this);
    }, exportId_);
    menu->Bind(wxEVT_MENU, [this](wxCommandEvent&) { if (play->IsEnabled()) listen(false); }, playId_);
    menu->Bind(wxEVT_MENU, [this](wxCommandEvent&) { if (compare->IsEnabled()) listen(true); }, compareId_);
    menu->Bind(wxEVT_MENU, [this](wxCommandEvent&) { if (stop->IsEnabled()) cancel(); }, stopId_);
    SetRunning(false);
    UpdateButtons();
    menu->AppendSeparator();
    for (int index : {0, 1}) {
        auto* item = menu->AppendRadioItem(wxID_ANY, index ? wxS("AquesTalk 記法") : wxS("通常文"));
        wxGetTopLevelParent(mode)->Bind(wxEVT_UPDATE_UI, [this, index](wxUpdateUIEvent& e) {
            if (mode->GetSelection() == index) e.Check(true);
        }, item->GetId());
        menu->Bind(wxEVT_MENU, [this, index](wxCommandEvent&) {
            if (mode->GetSelection() == index) return;
            mode->SetSelection(index);
            wxCommandEvent changed(wxEVT_CHOICE, mode->GetId());
            changed.SetEventObject(mode);
            changed.SetInt(index);
            mode->HandleWindowEvent(changed);
        }, item->GetId());
    }
    menu->AppendSeparator();
    CheckItem(menu, wxS("制作器と連携"), share);
    remember_ = menu->AppendCheckItem(wxID_ANY, wxS("試聴文を次回も使う"));
    menu->AppendSeparator();
    auto* details = menu->Append(wxID_ANY, wxS("試聴環境…"));
    menu->Bind(wxEVT_MENU, [this](wxCommandEvent&) { CheckEnvironment(true); }, details->GetId());
    menus->Append(menu, wxS("試聴(&P)"));
}
}
