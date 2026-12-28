// SPDX-License-Identifier: MIT
#pragma once

#include "NesoraVoiceFormat.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace nesora::maker {
namespace fs = std::filesystem;
using Json = nlohmann::json;
inline constexpr std::array<unsigned, 3> PreviewMinimum{0, 4, 0};

using Version = std::array<unsigned, 3>;
inline bool ParseVersion(const std::string& name, Version& result)
{
    if (name.compare(0, 4, "0-4.") != 0) return false;
    const char* first = name.data() + 4;
    const char* end = name.data() + name.size();
    for (size_t i = 0; i < result.size(); ++i) {
        const auto parsed = std::from_chars(first, end, result[i]);
        if (parsed.ec != std::errc{} || (parsed.ptr - first > 1 && *first == '0')) return false;
        if (i + 1 == result.size()) return parsed.ptr == end;
        if (parsed.ptr == end || *parsed.ptr != '.') return false;
        first = parsed.ptr + 1;
    }
    return false;
}

// Never construct a library path from a preference. It can only reorder
// discovered, compatible installations.
inline Json ReadSettings(const fs::path& path)
{
    if (!fs::exists(path)) return Json::object();
    const char* invalid = "settings/engines.json を読み取れません。";
    if (!fs::is_regular_file(path) || fs::file_size(path) > 65536) throw std::runtime_error(invalid);
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error(invalid);
    std::vector<std::set<std::string>> keys;
    auto settings = Json::parse(stream, [&](int depth, Json::parse_event_t event, Json& item) {
        if (depth > 24) throw std::runtime_error(invalid);
        if (event == Json::parse_event_t::object_start) keys.emplace_back();
        if (event == Json::parse_event_t::key && !keys.back().insert(item.get<std::string>()).second)
            throw std::runtime_error(invalid);
        if (event == Json::parse_event_t::object_end) keys.pop_back();
        return true;
    }, false);
    if (!settings.is_object()) throw std::runtime_error(invalid);
    return settings;
}

inline std::string DefaultVersion(const Json& settings)
{
    if (!settings.contains("defaultVersion")) return {};
    const auto& value = settings.at("defaultVersion");
    Version v{};
    if (!value.is_string() || !ParseVersion(value.get_ref<const std::string&>(), v))
        throw std::runtime_error("既定の本体の版が不正です。");
    return value.get<std::string>();
}

inline bool Compatible(const Json& meta, const std::string& version, const std::string& filename)
{
    auto has = [&](const char* key, const Json& value) {
        auto it = meta.find(key);
        return it != meta.end() && it->is_array() && std::find(it->begin(), it->end(), value) != it->end();
    };
    Version parsed{};
    return ParseVersion(version, parsed) && parsed >= PreviewMinimum &&
           meta.is_object() && meta.contains("id") && meta["id"] == "NesoraFuru" &&
           meta.contains("version") && meta["version"] == version &&
           meta.contains("library") && meta["library"] == filename &&
           meta.contains("abiVersion") && meta["abiVersion"].is_number_integer() && meta["abiVersion"] == 1 &&
           has("voiceFormatVersions", VoiceFormatVersion) && has("features", "ruleProsody") && has("features", "prosodyJson");
}

inline bool CompatibleManifest(const fs::path& dir, const fs::path& filename)
{
    const auto path = dir / "manifest.json";
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        // Retain the C API fallback for unpackaged developer builds only.
        if (ec) return false;
        const auto record = dir.parent_path().parent_path() / "packages/engine" / (dir.filename().u8string() + ".json");
        return !fs::exists(record, ec) && !ec;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    return Compatible(Json::parse(input, nullptr, false), dir.filename().u8string(), filename.u8string());
}

inline std::vector<std::pair<Version, fs::path>> Candidates(
    const fs::path& root, const fs::path& filename, const Json& voice)
{
    const auto engines = root / "nesora";
    Version minimum = PreviewMinimum;
    std::string preferred;
    if (voice.contains("engine")) {
        const auto& engine = voice.at("engine");
        preferred = engine.value("recommendedVersion", "");
        const auto required = engine.value("minimumVersion", "");
        if (!required.empty()) {
            Version parsed{};
            if (!ParseVersion(required, parsed)) throw std::runtime_error("最低対応本体の版が不正です。");
            minimum = (std::max)(minimum, parsed);
        }
    }
    std::vector<std::pair<Version, fs::path>> candidates;
    std::error_code ec;
    for (fs::directory_iterator it(engines, ec), end; !ec && it != end; it.increment(ec)) {
        Version version{};
        const auto& dir = it->path();
        std::error_code error;
        if (ParseVersion(dir.filename().u8string(), version) && version >= minimum &&
            fs::is_regular_file(dir / filename, error) && CompatibleManifest(dir, filename))
            candidates.emplace_back(version, dir);
    }
    std::string fallback;
    try {
        fallback = DefaultVersion(ReadSettings(root / "settings/engines.json"));
    } catch (const std::exception&) {
        // Settings are optional. The manager reports malformed files.
    }
    std::sort(candidates.rbegin(), candidates.rend());
    auto prioritize = [&](const std::string& name) {
        if (name.empty()) return;
        const auto pos = std::find_if(candidates.begin(), candidates.end(), [&](const auto& item) {
            return item.second.filename().u8string() == name;
        });
        if (pos != candidates.end()) std::rotate(candidates.begin(), pos, pos + 1);
    };
    prioritize(fallback);
    prioritize(preferred);
    return candidates;
}
} // namespace nesora::maker
