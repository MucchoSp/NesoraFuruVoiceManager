// SPDX-License-Identifier: MIT
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace diagnostics {
enum class State { Good, Info, Warning };
struct Result {
    std::string name, summary, details;
    State state = State::Good;
};
using Report = std::vector<Result>;
using Path = std::filesystem::path;

// The running installation supplies the DLL and dictionary even when the
// character browser is showing another installation.
Report Inspect(const Path& installation, const Path& characters, const Path& preferences);

// Shareable text only. Local diagnostic details can contain private paths.
// Omit the character folder unless the user opted in to sharing counts.
std::string EnvironmentInfo(const Path& installation, const Path& characters = {});
}
