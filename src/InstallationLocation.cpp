#include "InstallationLocation.h"

#include <filesystem>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#ifdef __WXMSW__
#include <wx/msw/registry.h>
#include <windows.h>
#elif defined(__WXOSX__)
#include <CoreFoundation/CoreFoundation.h>
#include <wx/osx/core/cfstring.h>
#endif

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
    constexpr auto name = "NESORA_FURU_PATH";
    if (!wxSetEnv(name, root))
        return false;

#ifdef __WXMSW__
    wxRegKey environment(wxRegKey::HKCU, wxS("Environment"));
    if (!environment.Create())
        return false;
    wxString previous;
    if (environment.HasValue(name) && environment.GetValueType(name) == wxRegKey::Type_String &&
        environment.QueryValue(name, previous) && previous == root)
        return true;
    if (!environment.SetValue(name, root))
        return false;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                        reinterpret_cast<LPARAM>(L"Environment"), SMTO_ABORTIFHUNG, 500, nullptr);
    return true;
#elif defined(__WXOSX__)
    const wxString home = wxFileName::GetHomeDir();
    if (home.empty())
        return false;
    const wxFileName agent(home + wxS("/Library/LaunchAgents"), wxS("org.nesora.furu.environment.plist"));
    if (!agent.DirExists() && !agent.Mkdir(wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL))
        return false;

    // Run the same launchctl command at the next GUI login.
    const wxCFStringRef variable{wxString::FromUTF8(name)};
    const wxCFStringRef path(root);
    const void* args[] = {CFSTR("/bin/launchctl"), CFSTR("setenv"), variable.get(), path.get()};
    wxCFRef<CFArrayRef> arguments(CFArrayCreate(nullptr, args, 4, &kCFTypeArrayCallBacks));
    const void* keys[] = {CFSTR("Label"), CFSTR("ProgramArguments"), CFSTR("RunAtLoad")};
    const void* values[] = {CFSTR("org.nesora.furu.environment"), arguments.get(), kCFBooleanTrue};
    wxCFRef<CFDictionaryRef> job(CFDictionaryCreate(nullptr, keys, values, 3,
                                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    wxCFRef<CFDataRef> plist(CFPropertyListCreateData(nullptr, job.get(),
                                kCFPropertyListBinaryFormat_v1_0, 0, nullptr));
    wxTempFile output(agent.GetFullPath());
    if (!plist.get() || !output.IsOpened() ||
        !output.Write(CFDataGetBytePtr(plist.get()), CFDataGetLength(plist.get())) || !output.Commit())
        return false;

    const auto value = root.utf8_string();
    const char* command[] = {"/bin/launchctl", "setenv", name, value.c_str(), nullptr};
    return wxExecute(command, wxEXEC_BLOCK) == 0;
#else
    wxString config;
    if (!wxGetEnv(wxS("XDG_CONFIG_HOME"), &config) || !config.StartsWith(wxS("/")))
    {
        const wxString home = wxFileName::GetHomeDir();
        if (home.empty())
            return false;
        config = home + wxS("/.config");
    }
    const wxFileName file(config + wxS("/environment.d"), wxS("60-nesora-furu.conf"));
    if (!file.DirExists() && !file.Mkdir(wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL))
        return false;
    wxString quoted = root;
    quoted.Replace(wxS("\\"), wxS("\\\\"));
    quoted.Replace(wxS("\""), wxS("\\\""));
    quoted.Replace(wxS("$"), wxS("$$"));
    wxTempFile output(file.GetFullPath());
    const wxString variable = wxString::FromUTF8(name);
    if (!output.IsOpened() || !output.Write(variable + wxS("=\"") + quoted + wxS("\"\n")) || !output.Commit())
        return false;

    const auto assignment = (variable + wxS("=") + root).utf8_string();
    const char* command[] = {"systemctl", "--user", "set-environment", assignment.c_str(), nullptr};
    return wxExecute(command, wxEXEC_BLOCK) == 0;
#endif
}
