#include "CharacterBrowser.h"
#include <NesoraTheme.h>
#include <wx/wfstream.h>
#include <algorithm>

namespace ui = nesora::theme;

namespace {
wxString Text(const std::string& text) { return wxString::FromUTF8(text); }

wxString SearchKey(const wxString& text)
{
    wxString key;
    const auto lower = text.Lower();
    for (auto ch : lower) {
        if (ch == ' ' || ch == '\t' || ch == 0x3000) continue;
        // Katakana and hiragana are interchangeable for reading searches.
        if (ch >= 0x30a1 && ch <= 0x30f6) key += wxUniChar(ch.GetValue() - 0x60);
        else key += ch;
    }
    return key;
}

wxImage LoadArt(const std::filesystem::path& file, int maxSide)
{
    if (file.empty()) return {};
    wxLogNull quiet;
    wxFileInputStream input(Text(file.u8string()));
    unsigned char header[24];
    if (!input.IsOk() || input.Read(header, sizeof(header)).LastRead() != sizeof(header)) return {};
    wxBitmapType type;
    if (header[0] == 0x89 && header[1] == 'P' && header[2] == 'N' && header[3] == 'G') {
        // PNG decoding allocates the entire raster before wxImage can scale it down.
        auto dimension = [&](int i) {
            return (uint32_t(header[i]) << 24) | (uint32_t(header[i+1]) << 16) |
                   (uint32_t(header[i+2]) << 8) | header[i+3];
        };
        if (uint64_t(dimension(16)) * dimension(20) > 32u * 1024 * 1024) return {};
        type = wxBITMAP_TYPE_PNG;
    } else if (header[0] == 0xff && header[1] == 0xd8) {
        type = wxBITMAP_TYPE_JPEG;
    } else return {};
    input.SeekI(0);
    wxImage image;
    image.SetOption(wxIMAGE_OPTION_MAX_WIDTH, maxSide);
    image.SetOption(wxIMAGE_OPTION_MAX_HEIGHT, maxSide);
    if (!image.LoadFile(input, type)) return {};
    return image;
}

wxBitmap FitImage(const wxImage& image, wxSize box)
{
    if (!image.IsOk() || box.x <= 0 || box.y <= 0) return {};
    const auto scale = std::min(double(box.x) / image.GetWidth(), double(box.y) / image.GetHeight());
    return wxBitmap(image.Scale(std::max(1, wxRound(image.GetWidth() * scale)),
                                std::max(1, wxRound(image.GetHeight() * scale)), wxIMAGE_QUALITY_HIGH));
}

void DrawCentered(wxDC& dc, const wxBitmap& bmp, const wxRect& area)
{
    dc.DrawBitmap(bmp, area.x + (area.width - bmp.GetWidth()) / 2,
                  area.y + (area.height - bmp.GetHeight()) / 2, true);
}
}

CharacterList::CharacterList(wxWindow* parent, const VoiceCatalog& catalog)
    : wxVListBox(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE), catalog_(catalog)
{
    SetName(wxS("キャラクター"));
    ui::Paint(this, ui::Surface::Content);
    Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& event) {
        icons_.clear();
        RefreshAll();
        event.Skip();
    });
}

void CharacterList::Reset()
{
    Clear();
    visible_.clear();
    icons_.clear();
    keys_.clear();
    for (const auto& item : catalog_.characters)
        keys_.push_back(SearchKey(Text(item.name)) + "\n" + SearchKey(Text(item.reading)));
}

int CharacterList::SelectedIndex() const
{
    const int row = GetSelection();
    return row == wxNOT_FOUND ? wxNOT_FOUND : visible_.at(row);
}

bool CharacterList::SelectIndex(int index)
{
    const auto row = std::find(visible_.begin(), visible_.end(), index);
    if (row == visible_.end()) return false;
    SetSelection(static_cast<int>(row - visible_.begin()));
    return true;
}

void CharacterList::Filter(const wxString& query, int preferred)
{
    const auto key = SearchKey(query);
    SetSelection(wxNOT_FOUND);
    visible_.clear();
    for (size_t i = 0; i < keys_.size(); ++i)
        if (key.empty() || keys_[i].Contains(key)) visible_.push_back(static_cast<int>(i));
    SetItemCount(visible_.size());
    if (!visible_.empty() && !SelectIndex(preferred)) SetSelection(0);
    Refresh();
}

wxCoord CharacterList::OnMeasureItem(size_t) const
{
    return std::max(FromDIP(44), 2 * GetCharHeight() + FromDIP(ui::tight)) + FromDIP(16);
}

void CharacterList::OnDrawItem(wxDC& dc, const wxRect& rect, size_t row) const
{
    const int index = visible_.at(row);
    const auto& item = catalog_.characters.at(index);
    const int gap = FromDIP(ui::gap), side = FromDIP(44);
    const int middle = rect.y + rect.height / 2;
    const bool selected = IsSelected(row);
    const auto fg = selected ? wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHTTEXT) : GetForegroundColour();
    const auto hint = selected || ui::UseSystemColours() ? fg : wxColour("#526379");
    if (selected) {
        dc.SetBrush(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT)));
        dc.SetPen(HasFocus() ? wxPen(fg, 1, wxPENSTYLE_DOT) : *wxTRANSPARENT_PEN);
        dc.DrawRectangle(rect);
    }
    const wxRect box(rect.x + gap, middle - side / 2, side, side);
    const auto [it, added] = icons_.try_emplace(index);
    if (added && !item.icon.empty()) it->second = FitImage(LoadArt(item.icon, side * 4), box.GetSize());
    if (it->second.IsOk()) {
        DrawCentered(dc, it->second, box);
    } else {
        const auto bg = ui::UseSystemColours() ? wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW) : wxColour("#E3EDFC");
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(bg));
        dc.DrawCircle(box.x + side / 2, middle, side / 2);
        dc.SetBrush(wxBrush(ui::UseSystemColours() ? GetForegroundColour() : wxColour("#526B93")));
        dc.DrawCircle(box.x + side / 2, middle - side / 8, side / 7);
        dc.DrawRoundedRectangle(box.x + side / 4, middle + side / 12, side / 2, side / 4, side / 8.);
    }
    const int x = box.GetRight() + gap + 1, right = rect.GetRight() - gap;
    const auto count = wxString::Format(wxS("%zu 件"), item.voices.size());
    dc.SetFont(ui::Font(ui::Type::Note));
    dc.SetTextForeground(hint);
    const auto size = dc.GetTextExtent(count);
    dc.DrawText(count, right - size.x, middle - size.y / 2);
    const int width = std::max(1, right - size.x - gap - x);
    auto draw = [&](const wxString& label, int y) {
        dc.DrawText(wxControl::Ellipsize(label, dc, wxELLIPSIZE_END, width), x, y);
    };
    if (!item.reading.empty()) draw(Text(item.reading), middle + FromDIP(1));
    dc.SetFont(ui::Font(ui::Type::Section));
    dc.SetTextForeground(fg);
    draw(Text(item.name) + (item.duplicateId ? wxS(" [ID 重複]") : wxS("")),
         middle - (item.reading.empty() ? dc.GetCharHeight() / 2 : dc.GetCharHeight() + FromDIP(1)));
}

CharacterProfile::CharacterProfile(wxWindow* parent)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE)
{
    ui::Paint(this, ui::Surface::Content);
    const int gap = FromDIP(ui::gap);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    name_ = ui::Label(this, {}, ui::Type::Title, wxST_ELLIPSIZE_END);
    reading_ = ui::Label(this, {}, ui::Type::Note, wxST_ELLIPSIZE_END);
    layout->Add(name_, 0, wxEXPAND);
    layout->Add(reading_, 0, wxEXPAND | wxTOP, FromDIP(ui::tight));
    portrait_ = new wxPanel(this);
    portrait_->SetName(wxS("立ち絵"));
    portrait_->DisableFocusFromKeyboard();
    portrait_->SetBackgroundStyle(wxBG_STYLE_PAINT);
    portrait_->SetMinSize(FromDIP(wxSize(1, 100)));
    portrait_->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
        scaled_ = wxNullBitmap;
        portrait_->Refresh();
        e.Skip();
    });
    portrait_->Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
        wxAutoBufferedPaintDC dc(portrait_);
        dc.SetBackground(wxBrush(GetBackgroundColour()));
        dc.Clear();
        const auto area = portrait_->GetClientRect();
        if (!scaled_.IsOk()) scaled_ = FitImage(art_, area.GetSize());
        if (scaled_.IsOk()) DrawCentered(dc, scaled_, area);
    });
    layout->Add(portrait_, 3, wxEXPAND | wxTOP, gap);
    style_ = ui::Label(this, {}, ui::Type::Section, wxST_ELLIPSIZE_END);
    layout->Add(style_, 0, wxEXPAND | wxTOP, gap);
    description_ = new wxTextCtrl(this, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize,
                                  wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
    description_->SetName(wxS("プロフィールと話し方の説明"));
    description_->SetMinSize(FromDIP(wxSize(1, 86)));
    ui::Paint(description_, ui::Surface::Content);
    layout->Add(description_, 2, wxEXPAND | wxTOP, gap);
    terms_ = ui::Button(this, wxS("利用規約…"));
    terms_->SetToolTip(wxS("キャラクターの共通規約と、選択中の話し方の個別規約を確認します。"));
    details_ = ui::Button(this, wxS("詳細…"));
    details_->SetToolTip(wxS("ID、ファイル形式、保存場所などを表示します。"));
    details_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ShowDetails(); });
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(terms_, 0, wxRIGHT, gap);
    buttons->Add(details_);
    layout->Add(buttons, 0, wxALIGN_RIGHT | wxTOP, gap);
    SetSizer(ui::Padded(this, layout));
}

void CharacterProfile::ResetArt()
{
    source_.clear();
    art_ = wxImage();
    scaled_ = wxNullBitmap;
}

void CharacterProfile::UpdateProfile(const Character* character, const VoiceInfo* voice, bool filtering)
{
    auto set = [](wxStaticText* label, const wxString& value) {
        label->SetLabelText(value);
        label->SetToolTip(value);
        label->Show(!value.empty());
    };
    metadata_.clear();
    terms_->Enable(character != nullptr);
    details_->Enable(character && voice);
    if (!character || !voice) {
        ResetArt();
        portrait_->Hide();
        set(name_, filtering ? wxS("該当するキャラクターなし") : wxS("キャラクター未選択"));
        set(reading_, {});
        set(style_, {});
        description_->ChangeValue(filtering ? wxS("名前や読みを変えて検索してください。")
                                            : wxS("フォルダーを開くか、キャラクターを作成してください。"));
        Layout();
        return;
    }
    const auto& item = *character;
    if (source_ != item.portrait) {
        ResetArt();
        source_ = item.portrait;
        art_ = LoadArt(source_, FromDIP(1200));
        portrait_->Refresh();
    }
    portrait_->Show(art_.IsOk());
    set(name_, Text(item.name));
    set(reading_, Text(item.reading));
    const bool unsupported = voice->format == VoiceInfo::Format::Unsupported;
    wxString label = Text(voice->Label());
    if (!voice->version.empty()) label += wxS("　バージョン ") + Text(voice->version);
    set(style_, label);
    ui::ShowState(style_, unsupported || voice->duplicateId || item.duplicateId ? ui::State::Warning : ui::State::Normal);

    wxArrayString lines;
    if (unsupported) lines.Add(wxS("未対応の声ファイル形式です。対応するバージョンの音諳を使用してください。"));
    if (item.duplicateId) lines.Add(wxS("同じ ID のキャラクターが複数あります。"));
    if (voice->duplicateId) lines.Add(wxS("同じ ID の話し方が複数あります。"));
    if (!item.author.empty()) lines.Add(wxS("作者　") + Text(item.author));
    if (!voice->author.empty() && voice->author != item.author) lines.Add(wxS("声の作者　") + Text(voice->author));
    if (!item.age.empty()) lines.Add(wxS("年齢　") + Text(item.age) + wxS(" 歳"));
    if (!item.description.empty() && voice->description != item.description &&
        voice->description.find(item.description + "\n") != 0 &&
        voice->description.find(item.description + "\r\n") != 0)
        lines.Add(Text(item.description));
    if (!voice->description.empty()) lines.Add(Text(voice->description));
    description_->ChangeValue(wxJoin(lines, '\n', 0));

    auto add = [this](const wxString& key, const std::string& value) {
        if (!value.empty()) metadata_ += key + wxS("　") + Text(value) + "\n";
    };
    add(wxS("キャラクター"), item.name);
    add(wxS("読み"), item.reading);
    add(wxS("キャラクター ID"), item.id);
    add(wxS("バージョン"), item.version);
    add(wxS("作者"), item.author);
    add(wxS("著作権表記"), item.copyright);
    add(wxS("派生元"), item.parentName);
    add(wxS("フォルダー"), item.folder.u8string());
    metadata_ += "\n";
    add(wxS("話し方"), voice->Label());
    add(wxS("声の名前"), voice->name);
    add(wxS("声の ID"), voice->id);
    add(wxS("声のバージョン"), voice->version);
    add(wxS("声の作者"), voice->author);
    add(wxS("声のファイル形式"), unsupported ? "未対応" : voice->format == VoiceInfo::Format::V2 ? "2" :
        voice->format == VoiceInfo::Format::V1 ? "1" : "従来形式");
    add(wxS("フォルダー"), voice->folder.u8string());
    Layout();
}

void CharacterProfile::ShowDetails()
{
    wxDialog dialog(this, wxID_ANY, wxS("キャラクターと話し方の詳細"), wxDefaultPosition,
                    FromDIP(wxSize(560, 460)), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    ui::Page(&dialog);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* text = new wxTextCtrl(&dialog, wxID_ANY, metadata_, wxDefaultPosition, wxDefaultSize,
                                wxTE_MULTILINE | wxTE_READONLY);
    ui::Paint(text, ui::Surface::Content);
    layout->Add(text, 1, wxEXPAND | wxBOTTOM, FromDIP(ui::inset));
    auto* close = ui::Button(&dialog, wxS("閉じる"), wxID_CANCEL);
    close->SetDefault();
    layout->Add(close, 0, wxALIGN_RIGHT);
    dialog.SetSizer(ui::Padded(&dialog, layout));
    dialog.SetMinSize(FromDIP(wxSize(320, 240)));
    dialog.CentreOnParent();
    dialog.ShowModal();
}
