#include "InstallationLocation.h"
#include <NesoraUserDirectory.h>

#include <filesystem>
#include <wx/file.h>
#include <wx/stdpaths.h>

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

    const auto config = nesora::UserDirectory();
    if (config.empty()) return false;
    std::error_code error;
    fs::create_directories(config, error);
    if (error)
        return false;

    const auto contents = "1\n" + root.utf8_string() + "\n";
    wxTempFile output(wxString::FromUTF8((config / "location.txt").u8string()));
    return output.IsOpened() && output.Write(contents.data(), contents.size()) && output.Commit();
}
