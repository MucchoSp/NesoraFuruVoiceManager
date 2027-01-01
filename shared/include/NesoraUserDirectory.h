// SPDX-License-Identifier: MIT
#pragma once
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/utils.h>
#include <cerrno>
#include <filesystem>
#include <string_view>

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

// Keep the old settings intact until a same-directory rename succeeds.
// wxTempFile::Commit closes before renaming, so its destructor can miss cleanup.
inline bool SaveUserFile(const std::filesystem::path& path, std::string_view bytes)
{
    if (!path.is_absolute()) return false;
    wxLogNull quiet; // A settings failure must not block startup or shutdown.
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return false;

    const auto prefix = "." + std::to_string(wxGetProcessId()) + ".";
    for (int attempt = 0; attempt < 16; ++attempt) {
        auto temp = path;
        temp += prefix + std::to_string(attempt) + ".tmp";
        const auto name = wxString::FromUTF8(temp.u8string());
        wxFile file;
        // Exclusive creation: never truncate or remove a pre-existing file.
        if (!file.Create(name, false, 0600)) {
            if (file.GetLastError() == EEXIST) continue;
            return false;
        }
        const bool written = file.Write(bytes.data(), bytes.size()) == bytes.size() && file.Flush();
        const bool closed = file.Close();
        if (written && closed) {
            // No fallback to copying over a destination locked against replacement.
            std::filesystem::rename(temp, path, ec);
            if (!ec) return true;
        }
        wxRemoveFile(name);
        return false;
    }
    return false;
}
}
