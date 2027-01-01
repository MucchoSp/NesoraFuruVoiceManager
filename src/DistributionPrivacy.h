// SPDX-License-Identifier: MIT
#pragma once
#include <string>
#include <nlohmann/json.hpp>

namespace characters::privacy {
// Inspect only outbound copies. Do not change installed data or imported archives.
// Return true for contacts that may be intentional. Reject paths and private fields.
bool CheckText(const std::string& text, const std::string& file);
bool CheckJson(const nlohmann::json& value, const std::string& file);
bool CleanImage(std::string& data, const std::string& file);
}
