// SPDX-License-Identifier: MIT
#pragma once

#include "NesoraUserDirectory.h"
#include <wx/wx.h>
#include <wx/display.h>
#include <wx/notebook.h>
#include <wx/scrolwin.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <vector>
#ifdef __WXMSW__
#include <wx/msw/wrapwin.h>
#endif

namespace nesora {
// wxScrolledWindow calls CalcMin directly on its root sizer. Nest the layout
// so its minimum is honoured even if the current tab has few controls.
inline void Scrollable(wxScrolledWindow* panel, wxSizer* layout, wxSize minimum)
{
    auto* outer = new wxBoxSizer(wxVERTICAL);
    layout->SetMinSize(panel->FromDIP(minimum));
    outer->Add(layout, 1, wxEXPAND);
    panel->SetSizer(outer);
    panel->SetScrollRate(panel->FromDIP(12), panel->FromDIP(12));
}

// Personal UI state only. Never resolve executable code or automatically open a document from it.
class Preferences {
    using Json = nlohmann::json;
    using Path = std::filesystem::path;
    Path file_;
    Json values_ = Json::object();
    static constexpr size_t limit = 256 * 1024;

    static int Number(const Json& obj, const char* key, int low, int high, int fallback)
    {
        const auto it = obj.find(key);
        if (it == obj.end() || !it->is_number_integer()) return fallback;
        const auto n = it->get<double>();
        return n >= low && n <= high ? static_cast<int>(n) : fallback;
    }

    static int Dpi(const wxDisplay& display)
    {
#ifdef __WXMSW__
        return std::max(1, int(std::lround(96 * display.GetScaleFactor())));
#else
        // wxGTK and wxMac already report window bounds in logical units.
        return 96;
#endif
    }

    static Json Window(wxFrame* frame)
    {
        wxRect rect = frame->GetRect();
        bool maximized = frame->IsMaximized();
#ifdef __WXMSW__
        WINDOWPLACEMENT wp{};
        wp.length = sizeof(wp);
        if (::GetWindowPlacement(static_cast<HWND>(frame->GetHandle()), &wp)) {
            if (frame->IsIconized()) maximized = (wp.flags & WPF_RESTORETOMAXIMIZED) != 0;
            // Windows retains the normal bounds even while minimized or maximized.
            // rcNormalPosition uses workspace coordinates, not screen coordinates.
            const auto& r = wp.rcNormalPosition;
            rect = wxRect(r.left, r.top, r.right - r.left, r.bottom - r.top);
            const int index = wxDisplay::GetFromRect(rect);
            if (index != wxNOT_FOUND) {
                wxDisplay display(index);
                rect.Offset(display.GetClientArea().GetPosition() - display.GetGeometry().GetPosition());
            }
        }
#endif
        const int index = wxDisplay::GetFromRect(rect);
        if (index == wxNOT_FOUND || rect.IsEmpty()) return Json::object();
        wxDisplay display(index);
        const auto area = display.GetClientArea();
        return {{"x", rect.x}, {"y", rect.y}, {"width", rect.width}, {"height", rect.height},
                {"originX", area.x}, {"originY", area.y}, {"dpi", Dpi(display)}, {"maximized", maximized}};
    }

public:
    explicit Preferences(const char* filename)
    {
        const auto dir = UserDirectory();
        if (dir.empty()) return;
        file_ = dir / filename;
        std::error_code ec;
        const auto size = std::filesystem::file_size(file_, ec);
        if (ec || size > limit) return;
        std::ifstream input(file_, std::ios::binary);
        if (!input) return;
        auto data = Json::parse(input, nullptr, false);
        if (!data.is_object()) return;
        const auto version = Number(data, "version", 1, 100000, 0);
        if (version == 1) values_ = std::move(data);
        else if (version > 1) file_.clear(); // Don't overwrite a newer app's settings.
    }

    bool Flag(const char* key, bool fallback = false) const
    {
        const auto it = values_.find(key);
        return it != values_.end() && it->is_boolean() ? it->get<bool>() : fallback;
    }

    int Integer(const char* key, int low, int high, int fallback) const
    {
        return Number(values_, key, low, high, fallback);
    }

    std::vector<Path> RecentFiles(size_t maximum) const
    {
        std::vector<Path> result;
        auto it = values_.find("recent");
        if (it == values_.end() || !it->is_array()) return result;
        for (const auto& item : *it) {
            if (!item.is_string()) continue;
            const auto& text = item.get_ref<const std::string&>();
            if (text.size() > 4096 || text.find_first_of("\r\n\t") != std::string::npos ||
                text.find('\0') != std::string::npos) continue;
            auto path = std::filesystem::u8path(text);
            if (path.is_absolute() && path.extension() == ".json" &&
                std::find(result.begin(), result.end(), path) == result.end()) result.push_back(path);
            if (result.size() == maximum) break;
        }
        return result;
    }

    std::string Text(const char* key, std::string fallback = {}) const
    {
        const auto it = values_.find(key);
        if (it == values_.end() || !it->is_string()) return fallback;
        const auto& text = it->get_ref<const std::string&>();
        if (text.size() > 32768 || text.find('\0') != std::string::npos) return fallback;
        return text;
    }

    Path Directory(const char* key, const Path& fallback = {}) const
    {
        const auto path = std::filesystem::u8path(Text(key));
        std::error_code ec;
        return path.is_absolute() && std::filesystem::is_directory(path, ec) ? path : fallback;
    }

    void SelectTab(wxNotebook* tabs, const char* key = "tab") const
    {
        const auto tab = Number(values_, key, 0, int(tabs->GetPageCount()) - 1, 0);
        if (tab != tabs->GetSelection()) tabs->SetSelection(tab);
    }

    void Restore(wxFrame* frame, wxSize initial, bool useWindow = true) const
    {
        frame->SetClientSize(frame->FromDIP(initial));
        const Json empty;
        const auto& win = useWindow && values_.contains("window") ? values_.at("window") : empty;
        auto coord = [&](const char* key, int def) { return Number(win, key, -100000, 100000, def); };
        wxRect rect(coord("x", -200000), coord("y", -200000),
                    Number(win, "width", 100, 64000, 0), Number(win, "height", 100, 64000, 0));
        const int index = rect.IsEmpty() ? wxNOT_FOUND : wxDisplay::GetFromRect(rect);
        wxDisplay display(index == wxNOT_FOUND ? 0 : index);
        const auto area = display.GetClientArea();
        const int dpi = Dpi(display);
        const double scale = double(dpi) / Number(win, "dpi", 48, 960, dpi);
        auto scaled = [scale](int n) { return int(std::lround(n * scale)); };
        auto size = rect.IsEmpty() ? frame->GetSize() : wxSize(scaled(rect.width), scaled(rect.height));
        wxSize minimum(360 * dpi / 96, 260 * dpi / 96);
        minimum.DecTo(area.GetSize());
        size.IncTo(minimum);
        size.DecTo(area.GetSize());
        wxPoint pos = area.GetPosition() + (area.GetSize() - size) / 2;
        if (index != wxNOT_FOUND) {
            pos.x = area.x + std::clamp(scaled(rect.x - coord("originX", area.x)), 0, area.width - size.x);
            pos.y = area.y + std::clamp(scaled(rect.y - coord("originY", area.y)), 0, area.height - size.y);
        }
        frame->SetMinSize(minimum);
        frame->SetSize(pos.x, pos.y, size.x, size.y, wxSIZE_ALLOW_MINUS_ONE);
        if (win.contains("maximized") && win.at("maximized") == true) frame->Maximize();
    }

    bool Save(wxFrame* frame, Json data, bool rememberWindow = true) const
    {
        if (file_.empty()) return false;
        data["version"] = 1;
        if (rememberWindow) data["window"] = Window(frame);
        auto bytes = data.dump(2, ' ', false, Json::error_handler_t::replace) + "\n";
        if (bytes.size() > limit) return false;
        return SaveUserFile(file_, bytes);
    }
};
}
