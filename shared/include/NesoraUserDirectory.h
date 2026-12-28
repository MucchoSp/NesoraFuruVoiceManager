// SPDX-License-Identifier: MIT
#pragma once
#include <wx/filename.h>
#include <wx/utils.h>
#include <filesystem>

namespace nesora {
inline std::filesystem::path UserDirectory()
{
    wxString base;
    auto vendor = "Nesora";
#ifdef __WXMSW__
    wxGetEnv(wxS("LOCALAPPDATA"), &base);
#elif defined(__WXOSX__)
    base = wxFileName::GetHomeDir();
    if (!base.empty()) base += "/Library/Application Support";
#else
    vendor = "nesora";
    if (!wxGetEnv("XDG_CONFIG_HOME", &base) || !base.StartsWith("/")) {
        base = wxFileName::GetHomeDir();
        if (!base.empty()) base += "/.config";
    }
#endif
    const auto root = std::filesystem::u8path(base.utf8_string());
    if (!root.is_absolute()) return {};
    return root / vendor / "NesoraFuru";
}
}
