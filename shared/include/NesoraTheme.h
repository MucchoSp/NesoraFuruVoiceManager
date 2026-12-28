#pragma once

#include <wx/wx.h>
#include <wx/dcmemory.h>
#include <wx/dcbuffer.h>
#include <wx/settings.h>
#include <wx/listctrl.h>
#ifdef __WXMSW__
#include <wx/msw/wrapwin.h>
#endif

namespace nesora::theme {

// Sizes are in DIPs until a window is available for conversion.
inline constexpr int tight = 4, gap = 8, inset = 12, margin = 16;
inline constexpr int buttonHeight = 32, launchHeight = 36;

enum class App { Manager, Voice, Prosody };
enum class Type { Title, Section, Body, Note, Code };
enum class Surface { Page, Content, Heading, Hint, Accent };

inline wxColour Accent(App app)
{
    switch (app) {
    case App::Voice: return wxColour(0xC5, 0xDE, 0x8C);
    case App::Prosody: return wxColour(0xEA, 0x55, 0x55);
    default: return wxColour(0x16, 0x2E, 0x5A);
    }
}

inline wxFont Font(Type type)
{
    auto font = wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT);
    const int base = wxMax(9, font.GetPointSize());
    font.SetPointSize(base + (type == Type::Title ? 5 : type == Type::Note ? 0 : 1));
    if (type == Type::Title || type == Type::Section) font.SetWeight(wxFONTWEIGHT_BOLD);
    if (type == Type::Code) return wxFont(wxFontInfo(base + 1).Family(wxFONTFAMILY_TELETYPE));
    return font;
}

inline bool UseSystemColours()
{
#ifdef __WXMSW__
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    if (::SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON)) return true;
#endif
    return wxSystemSettings::GetAppearance().IsDark();
}

enum class State { Normal, Active, Success, Warning, Error };

inline wxColour StateColour(State state)
{
    if (UseSystemColours()) return wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT);
    switch (state) {
    case State::Active: return wxColour("#2364C7");
    case State::Success: return wxColour("#08664F");
    case State::Warning: return wxColour("#9B4914");
    case State::Error: return wxColour("#AD2938");
    default: return Accent(App::Manager);
    }
}

inline void ShowState(wxWindow* label, State state)
{
    if (label->SetForegroundColour(StateColour(state))) label->Refresh();
}

inline void Validate(wxTextCtrl* input, bool valid)
{
    const auto colour = UseSystemColours() ? wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW)
                                           : valid ? *wxWHITE : wxColour("#FFDEDE");
    if (input->SetBackgroundColour(colour)) input->Refresh();
}

// Read the system palette at paint time so changes also reach custom plots.
struct Plot {
    bool system = UseSystemColours();
    wxColour background = system ? wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW) : *wxWHITE;
    wxColour text = system ? wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT) : wxColour("#1D2C40");
    wxColour muted = system ? text : wxColour("#526379");
    wxColour grid = system ? wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT) : wxColour("#CED8E4");
    wxColour current = system ? text : wxColour("#2364C7");
    wxColour selected = system ? text : wxColour("#9B4914");
    wxColour secondary = system ? text : wxColour("#7891B0");

    wxPen Curve(const wxWindow* window, bool reference = false) const {
        return reference ? wxPen(muted, window->FromDIP(2), wxPENSTYLE_SHORT_DASH)
                         : wxPen(current, window->FromDIP(3));
    }
    void Prepare(wxDC& dc) const {
        dc.SetFont(Font(Type::Note));
        dc.SetTextForeground(muted);
        dc.SetBackground(wxBrush(background));
        dc.Clear();
    }
};

// Leave selection, focus, disabled text and button states to the platform.
inline void Paint(wxWindow* window, Surface surface, App app = App::Manager)
{
    const auto apply = [window, surface, app] {
        const bool system = UseSystemColours();
        const auto text = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT);
        switch (surface) {
        case Surface::Page:
            window->SetBackgroundColour(system ? wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW)
                                               : wxColour(0xF3, 0xF6, 0xFA));
            break;
        case Surface::Content:
            window->SetBackgroundColour(system ? wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW)
                                               : *wxWHITE);
            window->SetForegroundColour(system ? text : wxColour(0x1D, 0x2C, 0x40));
            break;
        case Surface::Heading:
            window->SetForegroundColour(system ? text : Accent(App::Manager));
            break;
        case Surface::Hint:
            window->SetForegroundColour(system ? text : wxColour(0x52, 0x63, 0x79));
            break;
        case Surface::Accent:
            window->SetBackgroundColour(system ? text : Accent(app));
            break;
        }
    };
    apply();
    window->Bind(wxEVT_SYS_COLOUR_CHANGED, [apply](wxSysColourChangedEvent& e) {
        apply();
        e.Skip();
    });
}

inline void Page(wxWindow* parent)
{
    parent->SetFont(Font(Type::Body));
    Paint(parent, Surface::Page);
}

inline wxStaticText* Label(wxWindow* parent, const wxString& text, Type type, long style = 0)
{
    if (style & wxST_ELLIPSIZE_MASK) style |= wxST_NO_AUTORESIZE;
    auto* label = new wxStaticText(parent, wxID_ANY, text, wxDefaultPosition, wxDefaultSize, style);
    label->SetFont(Font(type));
    if (type != Type::Body && type != Type::Code)
        Paint(label, type == Type::Note ? Surface::Hint : Surface::Heading);
    if (style & wxST_ELLIPSIZE_MASK) label->SetMinSize(wxSize(1, label->GetCharHeight()));
    return label;
}

inline wxPanel* CurveKey(wxWindow* parent, const wxString& text, bool reference = false,
                         wxStaticText** caption = nullptr) {
    auto* key = new wxPanel(parent);
    key->SetBackgroundColour(parent->GetBackgroundColour());
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto* sample = new wxPanel(key, wxID_ANY, wxDefaultPosition, key->FromDIP(wxSize(26, 12)));
    sample->SetBackgroundStyle(wxBG_STYLE_PAINT);
    sample->Bind(wxEVT_PAINT, [sample, key, reference](wxPaintEvent&) {
        wxAutoBufferedPaintDC dc(sample);
        dc.SetBackground(wxBrush(key->GetBackgroundColour()));
        dc.Clear();
        dc.SetPen(Plot{}.Curve(sample, reference));
        const auto size = sample->GetClientSize();
        dc.DrawLine(0, size.y / 2, size.x, size.y / 2);
    });
    row->Add(sample, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, key->FromDIP(tight));
    auto* label = Label(key, text, Type::Note);
    row->Add(label, 0, wxALIGN_CENTER_VERTICAL);
    if (caption) *caption = label;
    key->SetSizer(row);
    return key;
}

inline wxBoxSizer* HeaderRow(wxWindow* parent, App app)
{
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto* bar = new wxPanel(parent, wxID_ANY, wxDefaultPosition, parent->FromDIP(wxSize(4, 24)));
    bar->DisableFocusFromKeyboard();
    Paint(bar, Surface::Accent, app);
    row->Add(bar, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, parent->FromDIP(gap));
    return row;
}

inline wxBoxSizer* Header(wxWindow* parent, const wxString& title, App app = App::Manager)
{
    auto* row = HeaderRow(parent, app);
    row->Add(Label(parent, title, Type::Title), 0, wxALIGN_CENTER_VERTICAL);
    row->AddStretchSpacer();
    return row;
}

inline wxBoxSizer* DocumentHeader(wxWindow* parent, wxStaticText*& title, wxStaticText*& modified,
                                  App app, const wxString& initial)
{
    auto* row = HeaderRow(parent, app);
    title = Label(parent, initial, Type::Title, wxST_ELLIPSIZE_END);
    row->Add(title, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, parent->FromDIP(gap));
    modified = Label(parent, wxS("未保存"), Type::Section);
    ShowState(modified, State::Warning);
    row->Add(modified, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, parent->FromDIP(inset));
    modified->Hide();
    return row;
}

inline wxBoxSizer* Padded(wxWindow* parent, wxSizer* content)
{
    auto* page = new wxBoxSizer(wxVERTICAL);
    page->Add(content, 1, wxEXPAND | wxALL, parent->FromDIP(margin));
    return page;
}

inline void FillLastColumn(wxListCtrl* list, int minimum)
{
    list->Bind(wxEVT_SIZE, [list, minimum](wxSizeEvent& event) {
        const int last = list->GetColumnCount() - 1;
        int width = list->GetClientSize().x;
        for (int i = 0; i < last; ++i) width -= list->GetColumnWidth(i);
        width = wxMax(list->FromDIP(minimum), width);
        if (last >= 0 && list->GetColumnWidth(last) != width) list->SetColumnWidth(last, width);
        event.Skip();
    });
}

inline void SizeButton(wxWindow* button, int height = buttonHeight)
{
    button->SetMinSize(wxSize(-1, wxMax(button->FromDIP(height), button->GetBestSize().y)));
}

inline wxButton* Button(wxWindow* parent, const wxString& title, wxWindowID id = wxID_ANY)
{
    auto* button = new wxButton(parent, id, title);
    SizeButton(button);
    return button;
}

inline wxButton* Launcher(wxWindow* parent, const wxString& title, App app)
{
    auto* button = new wxButton(parent, wxID_ANY, title);
    button->SetFont(Font(Type::Section));
    wxBitmap chip(parent->FromDIP(wxSize(10, 10)));
    {
        wxMemoryDC dc(chip);
        dc.SetBackground(wxBrush(Accent(app)));
        dc.Clear();
    }
    button->SetBitmap(chip);
    button->SetBitmapMargins(parent->FromDIP(gap), 0);
    SizeButton(button, launchHeight);
    return button;
}

} // namespace nesora::theme
