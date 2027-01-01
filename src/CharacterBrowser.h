#pragma once

#include "VoiceCatalog.h"
#include <wx/wx.h>
#include <wx/vlbox.h>
#include <map>

// Row numbers change with the search string. Only catalog indices leave this control.
class CharacterList final : public wxVListBox {
public:
    CharacterList(wxWindow* parent, const VoiceCatalog& catalog);
    void Reset();
    void Filter(const wxString& query, int preferred);
    int SelectedIndex() const;
    bool SelectIndex(int index);

private:
    const VoiceCatalog& catalog_;
    std::vector<int> visible_;
    std::vector<wxString> keys_;
    mutable std::map<int, wxBitmap> icons_;
    void OnDrawItem(wxDC& dc, const wxRect& rect, size_t row) const override;
    wxCoord OnMeasureItem(size_t row) const override;
};

class CharacterProfile final : public wxPanel {
public:
    explicit CharacterProfile(wxWindow* parent);
    void UpdateProfile(const Character* character, const VoiceInfo* voice, bool filtering);
    void ResetArt();
    wxButton* TermsButton() const { return terms_; }

private:
    wxPanel* portrait_;
    std::filesystem::path source_;
    wxImage art_;
    wxBitmap scaled_;
    wxStaticText *name_, *reading_, *style_;
    wxTextCtrl* description_;
    wxButton *details_, *terms_;
    wxString metadata_;
    void ShowDetails();
};
