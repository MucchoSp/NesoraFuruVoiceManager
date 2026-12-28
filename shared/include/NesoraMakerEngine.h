// SPDX-License-Identifier: MIT
#pragma once

// Header-only client for the two wxWidgets preview workers, not linked into the engine.
#include "NesoraCAPI.h"
#include "NesoraUserDirectory.h"
#include "NesoraEngineLoader.h"
#include <wx/dynlib.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

namespace nesora::maker {
namespace fs = std::filesystem;

inline fs::path Installation()
{
    // A portable installation takes precedence over stale registrations.
    // Never resolve executable code from a selected voice, dictionary or working directory.
    const auto exe = fs::u8path(wxStandardPaths::Get().GetExecutablePath().utf8_string());
    const auto apps = exe.parent_path().parent_path();
    if (apps.is_absolute() && apps.filename() == "applications") return apps.parent_path();

    auto installed = [](const fs::path& path) {
        std::error_code ec;
        return path.is_absolute() && fs::is_directory(path / "nesora", ec);
    };
    for (auto key : {wxS("NESORA_FURU_PATH"), wxS("NESORA_FURU_ROOT")}) {
        wxString value;
        if (wxGetEnv(key, &value)) {
            auto path = fs::u8path(value.utf8_string());
            if (installed(path)) return path;
        }
    }
    const auto config = UserDirectory();
    if (config.is_absolute()) {
        std::ifstream location(config / "location.txt");
        std::string format, path;
        if (std::getline(location, format) && format == "1" && std::getline(location, path) &&
            installed(fs::u8path(path))) return fs::u8path(path);
    }
    for (auto dir = exe.parent_path(); dir.has_relative_path(); dir = dir.parent_path())
        if (installed(dir)) return dir;
    return {};
}

} // namespace nesora::maker
