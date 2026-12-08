#include "InstallationLocation.h"

#include <filesystem>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

namespace fs = std::filesystem;

wxString GetInstallationRoot()
{
    const auto executable = fs::u8path(wxStandardPaths::Get().GetExecutablePath().utf8_string());
    if (!executable.is_absolute())
        return {};
    auto root = executable.parent_path();
#ifdef __WXOSX__
    // For a bundled manager the installation folders sit beside the .app.
    if (root.filename() == "MacOS" && root.parent_path().filename() == "Contents" &&
        root.parent_path().parent_path().extension() == ".app")
        root = root.parent_path().parent_path().parent_path();
#endif
    return wxString::FromUTF8(root.u8string());
}

bool SaveInstallationRoot(const wxString& root)
{
    // A line break in the path cannot be represented by the two-line format.
    if (root.empty() || root.Contains(wxS("\r")) || root.Contains(wxS("\n")))
        return false;

    wxString config;
    auto vendor = wxS("Nesora");
#ifdef __WXMSW__
    wxGetEnv(wxS("LOCALAPPDATA"), &config);
#elif defined(__WXOSX__)
    const wxString home = wxFileName::GetHomeDir();
    if (home.empty())
        return false;
    config = home + wxS("/Library/Application Support");
#else
    vendor = wxS("nesora");
    if (!wxGetEnv(wxS("XDG_CONFIG_HOME"), &config) || !config.StartsWith(wxS("/")))
    {
        const wxString home = wxFileName::GetHomeDir();
        if (home.empty())
            return false;
        config = home + wxS("/.config");
    }
#endif
    if (config.empty() || !wxFileName::DirName(config).IsAbsolute())
        return false;

    wxFileName location(config, wxS("location.txt"));
    location.AppendDir(vendor);
    location.AppendDir(wxS("NesoraFuru"));
    std::error_code error;
    fs::create_directories(fs::u8path(location.GetPath().utf8_string()), error);
    if (error)
        return false;

    const auto contents = "1\n" + root.utf8_string() + "\n";
    wxTempFile output(location.GetFullPath());
    return output.IsOpened() && output.Write(contents.data(), contents.size()) && output.Commit();
}
