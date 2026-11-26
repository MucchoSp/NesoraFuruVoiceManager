#include "InstallationLocation.h"

#include <filesystem>
#include <nlohmann/json.hpp>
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
    wxString base;
#ifdef __WXMSW__
    wxGetEnv(wxS("LOCALAPPDATA"), &base);
#elif defined(__WXOSX__)
    base = wxFileName::GetHomeDir() + wxS("/Library/Application Support");
#else
    if (!wxGetEnv(wxS("XDG_CONFIG_HOME"), &base) || !wxFileName::DirName(base).IsAbsolute())
        base = wxFileName::GetHomeDir() + wxS("/.config");
#endif
    if (base.empty() || !wxFileName::DirName(base).IsAbsolute())
        return false;

    wxFileName location(base, wxS("location.json"));
#if defined(__WXMSW__) || defined(__WXOSX__)
    location.AppendDir(wxS("Nesora"));
#else
    location.AppendDir(wxS("nesora"));
#endif
    location.AppendDir(wxS("NesoraFuru"));
    if (!location.DirExists() && !location.Mkdir(wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL))
        return false;

    const nlohmann::json data = {{"version", 1}, {"root", fs::u8path(root.utf8_string()).generic_u8string()}};
    const auto contents = data.dump(2) + "\n";
    wxTempFile output(location.GetFullPath());
    return output.IsOpened() && output.Write(contents.data(), contents.size()) && output.Commit();
}
