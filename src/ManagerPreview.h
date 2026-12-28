// SPDX-License-Identifier: MIT
#pragma once

#include "VoiceCatalog.h"
#include <wx/wx.h>
#include <wx/sound.h>
#include <memory>

// The process which loads the synthesis DLL never creates the manager frame.
int RunManagerPreview(const wxString& request);

class ManagerPreview final : public wxPanel {
public:
    explicit ManagerPreview(wxWindow* parent);
    ~ManagerPreview() override;
    void Select(const VoiceInfo* voice);
    void Play();
    void Stop();
    bool Running() const;
    wxButton *play, *stop;

private:
    struct Job;
    Job* job_ = nullptr;
    wxTimer timer_;
    std::string wave_;
    std::unique_ptr<wxSound> sound_;
    std::filesystem::path folder_;
    wxChoice* mode_;
    wxTextCtrl* input_;
    wxButton* reset_;
    wxStaticText *activity_, *engine_;
    wxString samples_[2], texts_[2];
    int format_ = 0;

    void UpdateControls();
    void Finished(Job& job, int status);
};
