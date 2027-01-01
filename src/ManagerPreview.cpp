// SPDX-License-Identifier: MIT
#include "ManagerPreview.h"
#include <NesoraPreviewChannel.h>
#include <NesoraTheme.h>
#include <NesoraFeedback.h>
#include <nlohmann/json.hpp>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/process.h>
#include <wx/stdpaths.h>
#include <cstdint>
#include <cstring>
#include <random>

namespace ui = nesora::theme;
namespace feedback = nesora::feedback;

namespace {
wxString Trim(wxString value) { return value.Trim().Trim(false); }

// The ABI 1 renderer writes a 44-byte PCM header followed by mono samples.
int Duration(const std::string& wave)
{
    if (wave.size() <= 44 || std::memcmp(wave.data(), "RIFF", 4) ||
        std::memcmp(wave.data() + 8, "WAVEfmt ", 8) || std::memcmp(wave.data() + 36, "data", 4)) return 0;
    auto word = [&wave](int offset) {
        const auto p = reinterpret_cast<const unsigned char*>(wave.data() + offset);
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    };
    const auto size = word(40), rate = word(28);
    if (!rate || size != wave.size() - 44 || size > 30ULL * rate) return 0;
    return static_cast<int>(1000ULL * size / rate) + 100;
}
}

struct ManagerPreview::Job final : nesora::preview::Process {
    ManagerPreview* owner = nullptr;
#ifndef _WIN32
    wxString request;
    ~Job() override { Cleanup(); }
    void Cleanup()
    {
        if (request.empty()) return;
        wxLogNull quiet;
        if (wxFileExists(request)) wxRemoveFile(request);
        if (wxFileExists(request + ".wav")) wxRemoveFile(request + ".wav");
    }
#endif
    void OnTerminate(int, int status) override
    {
        std::unique_ptr<Job> release(this);
        if (owner) owner->Finished(*this, status);
    }
};

ManagerPreview::ManagerPreview(wxWindow* parent) : wxPanel(parent), timer_(this)
{
    ui::Page(this);
    const auto gap = FromDIP(ui::gap);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto add = [&](wxWindow* child) { row->Add(child, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap); };
    add(ui::Label(this, wxS("試聴"), ui::Type::Section));
    mode_ = new wxChoice(this, wxID_ANY);
    mode_->Append(wxS("通常文"));
    mode_->Append(wxS("AquesTalk 記法"));
    mode_->SetSelection(0);
    mode_->SetName(wxS("入力形式"));
    add(mode_);
    reset_ = ui::Button(this, wxS("試聴文に戻す"));
    reset_->SetToolTip(wxS("この話し方に登録された試聴文に戻します。未登録の場合は例文に戻します。"));
    add(reset_);
    activity_ = ui::Label(this, wxS("試聴中"), ui::Type::Section);
    ui::ShowState(activity_, ui::State::Active);
    add(activity_);
    engine_ = ui::Label(this, {}, ui::Type::Note, wxST_ELLIPSIZE_MIDDLE | wxALIGN_RIGHT);
    row->Add(engine_, 1, wxALIGN_CENTER_VERTICAL);
    layout->Add(row, 0, wxEXPAND | wxBOTTOM, gap);
    auto* controls = new wxBoxSizer(wxHORIZONTAL);
    input_ = new wxTextCtrl(this, wxID_ANY, {}, wxDefaultPosition, FromDIP(wxSize(-1, 48)),
                            wxTE_MULTILINE | wxTE_RICH2);
    input_->SetName(wxS("試聴文"));
    input_->SetToolTip(wxS("Enter で読み上げ、Shift+Enter で改行します。試聴文の編集は保存されません。"));
    ui::Paint(input_, ui::Surface::Content);
    controls->Add(input_, 1, wxEXPAND);
    play = ui::Button(this, wxS("読み上げ"));
    play->SetFont(GetFont().Bold());
    play->SetToolTip(wxS("選択中の話し方で読み上げます（F5）。"));
    stop = ui::Button(this, wxS("停止"));
    stop->SetToolTip(wxS("試聴を停止します（Esc）。"));
    for (auto* button : {play, stop}) controls->Add(button, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    layout->Add(controls, 0, wxEXPAND);
    SetSizer(layout);

    mode_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        Stop();
        texts_[format_] = input_->GetValue();
        format_ = mode_->GetSelection();
        input_->ChangeValue(texts_[format_]);
        UpdateControls();
    });
    reset_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        input_->SetValue(samples_[format_]);
    });
    input_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
        Stop();
        UpdateControls();
    });
    // RichEdit handles Enter on key-down. Consume the corresponding character
    // event too, but leave modified keys (including Shift+Enter) to the editor.
    auto enter = [this](wxKeyEvent& e) {
        if (e.GetModifiers() != wxMOD_NONE ||
            (e.GetKeyCode() != WXK_RETURN && e.GetKeyCode() != WXK_NUMPAD_ENTER)) {
            e.Skip();
            return;
        }
        if (e.GetEventType() == wxEVT_KEY_DOWN && !e.IsAutoRepeat()) Play();
    };
    input_->Bind(wxEVT_KEY_DOWN, enter);
    input_->Bind(wxEVT_CHAR, enter);
    play->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Play(); });
    stop->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Stop(); });
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
        if (!sound_ || timer_.IsRunning()) return;
        Stop();
        feedback::Completed(this);
    }, timer_.GetId());
}

ManagerPreview::~ManagerPreview() { Stop(); }

ManagerPreview::Draft ManagerPreview::CaptureDraft() const
{
    Draft draft;
    // The active editor is committed to texts_ only when switching modes.
    for (int i = 0; i < 2; ++i) {
        const auto text = i == format_ ? input_->GetValue() : texts_[i];
        if (text != samples_[i]) draft.edits[i] = text;
    }
    input_->GetSelection(&draft.start, &draft.end);
    return draft;
}

void ManagerPreview::RestoreDraft(const Draft& draft)
{
    // Select() has already installed the new samples. Keep them as reset targets.
    for (int i = 0; i < 2; ++i)
        if (draft.edits[i]) texts_[i] = *draft.edits[i];
    if (draft.edits[format_]) {
        input_->ChangeValue(texts_[format_]);
        input_->SetSelection(draft.start, draft.end);
        UpdateControls();
    }
}

void ManagerPreview::Select(const VoiceInfo* voice)
{
    Stop();
    folder_ = voice ? voice->folder : std::filesystem::path{};
    samples_[0] = voice ? wxString::FromUTF8(voice->sampleText) : wxString{};
    samples_[1] = voice ? wxString::FromUTF8(voice->sampleAques) : wxString{};
    if (voice) {
        if (Trim(samples_[0]).empty()) samples_[0] = wxS("こんにちは。音諳です。");
        if (Trim(samples_[1]).empty()) samples_[1] = wxS("ア'メガ/フル、アシタモ/フル？");
    }
    texts_[0] = samples_[0];
    texts_[1] = samples_[1];
    input_->ChangeValue(texts_[format_]);
    input_->Enable(voice != nullptr);
    mode_->Enable(voice != nullptr);
    engine_->SetLabelText(voice ? wxS("使用本体　未読み込み") : wxS(""));
    UpdateControls();
}

bool ManagerPreview::Running() const { return job_ || sound_; }

void ManagerPreview::UpdateControls()
{
    const bool enabled = !folder_.empty();
    play->Enable(enabled && !job_ && !Trim(input_->GetValue()).empty());
    reset_->Enable(enabled && input_->GetValue() != samples_[format_]);
    stop->Enable(Running());
    activity_->Show(Running());
    Layout();
}

void ManagerPreview::Stop()
{
    if (!Running()) return;
    if (job_) {
        job_->owner = nullptr;
        nesora::preview::Cancel(job_);
        job_ = nullptr;
    }
    if (sound_) {
        timer_.Stop();
        wxSound::Stop();
        sound_.reset();
        wave_.clear();
    }
    UpdateControls();
    feedback::Stopped(this);
}

void ManagerPreview::Play()
{
    if (!play->IsEnabled()) return;
    Stop();
    const auto text = Trim(input_->GetValue()).utf8_string();
    if (text.size() > 1023) {
        feedback::Show(this, feedback::PreviewProblem(wxS("試聴文は UTF-8 で 1023 バイト以内にしてください。"), true, {}));
        return;
    }
    auto job = std::make_unique<Job>();
    try {
        const auto data = nlohmann::json{{"folder", folder_.u8string()}, {"text", text}, {"aques", format_ == 1}}.dump();
#ifdef _WIN32
        job->Launch(data);
#else
        wxFile file;
        std::random_device random;
        const auto name = wxString::Format("nesora-manager-%08x%08x.json", random(), random());
        const auto path = wxFileName(wxFileName::GetTempDir(), name).GetFullPath();
        if (!file.Create(path, false, 0600)) throw std::runtime_error("試聴用の一時ファイルを作成できません。");
        job->request = path;
        if (file.Write(data.data(), data.size()) != data.size() || !file.Close())
            throw std::runtime_error("試聴用の一時ファイルを作成できません。");
        const auto exe = wxStandardPaths::Get().GetExecutablePath();
        const wchar_t* args[] = {exe.wc_str(), L"--preview", job->request.wc_str(), nullptr};
        if (!wxExecute(args, wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE, job.get()))
            throw std::runtime_error("試聴用プロセスを起動できません。");
#endif
        job->owner = this;
        job_ = job.release();
        UpdateControls();
        feedback::Synthesizing(this);
    } catch (const std::exception& e) {
        feedback::Show(this, feedback::PreviewProblem(wxString::FromUTF8(e.what()), true, {}));
    }
}

void ManagerPreview::Finished(Job& job, int status)
{
    job_ = nullptr;
    wxString report;
    int duration = 0;
#ifdef _WIN32
    auto reply = job.Receive(status);
    report = wxString::FromUTF8(reply.report);
    if (!status && !report.empty() && reply.wave.size() <= 3000000) {
        wave_ = std::move(reply.wave);
        duration = Duration(wave_);
    }
#else
    {
        wxLogNull quiet;
        wxFile file(job.request);
        if ((status == 0 || status == 2) && file.IsOpened()) file.ReadAll(&report, wxConvUTF8);
        if (!status && !report.empty()) {
            wxFile audio(job.request + ".wav");
            if (audio.IsOpened() && audio.Length() > 44 && audio.Length() <= 3000000) {
                wave_.resize(static_cast<size_t>(audio.Length()));
                if (audio.Read(wave_.data(), wave_.size()) == static_cast<wxFileOffset>(wave_.size()))
                    duration = Duration(wave_);
            }
        }
    }
#endif
    if (!duration) {
        wave_.clear();
        UpdateControls();
        if (status != 2 || report.empty()) report = wxS("試聴用プロセスから有効な音声を取得できませんでした。");
        feedback::Show(this, feedback::PreviewProblem(report, true, wxString::FromUTF8(folder_.u8string())));
        return;
    }
    engine_->SetLabelText(wxS("使用本体　") + report);
    sound_ = std::make_unique<wxSound>(wave_.size(), wave_.data());
    if (!sound_->IsOk() || !sound_->Play(wxSOUND_ASYNC)) {
        sound_.reset();
        wave_.clear();
        UpdateControls();
        feedback::PlaybackError(this, report);
        return;
    }
    timer_.StartOnce(duration);
    UpdateControls();
    feedback::Playing(this);
}
