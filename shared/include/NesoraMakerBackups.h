// SPDX-License-Identifier: MIT
#pragma once

#include "NesoraDialogs.h"
#include "NesoraDirectoryLock.h"
#include "NesoraUserDirectory.h"
#include <wx/regex.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

namespace nesora::backups {
namespace fs = std::filesystem;
enum class Kind { Voice, Prosody };
struct Policy {
    bool enabled = true;
    int generations = 10;
};

inline fs::path Root(Kind kind)
{
    const auto root = UserDirectory();
    if (root.empty()) throw std::runtime_error("ユーザー設定の保存先を取得できません。");
    return root / "backups" / (kind == Kind::Voice ? "voice" : "prosody");
}

inline fs::path Directory(Kind kind, const fs::path& target)
{
    auto path = fs::weakly_canonical(fs::absolute(target)).generic_u8string();
#ifdef __WXMSW__
    path = wxString::FromUTF8(path).Lower().utf8_string();
#endif
    // Stable FNV-1a key across builds. Copies of the same voice have independent histories.
    std::uint64_t key = 14695981039346656037ULL;
    for (unsigned char c : path) key = (key ^ c) * 1099511628211ULL;
    return Root(kind) / std::to_string(key);
}

inline std::vector<fs::path> Entries(const fs::path& directory)
{
    std::vector<fs::path> paths;
    if (!fs::exists(directory)) return paths;
    // Only prune files named by this application, never arbitrary JSON in the folder.
    const wxRegEx pattern(wxS("^backup-[0-9]{4}-[0-9]{2}-[0-9]{2}_")
                          wxS("[0-9]{2}-[0-9]{2}-[0-9]{2}\\.[0-9]{6}-[0-9]{10}\\.json$"));
    for (const auto& entry : fs::directory_iterator(directory)) {
        if (pattern.Matches(wxString::FromUTF8(entry.path().filename().u8string())) &&
            fs::is_regular_file(entry.symlink_status()))
            paths.push_back(entry.path());
    }
    std::sort(paths.rbegin(), paths.rend());
    return paths;
}

inline fs::path Capture(Kind kind, const fs::path& target, const std::string& original)
{
    const auto directory = Directory(kind, target);
    fs::create_directories(directory);
    using namespace std::chrono;
    auto stamp = duration_cast<microseconds>(system_clock::now().time_since_epoch()).count();
    for (;;) {
        auto date = wxDateTime(static_cast<time_t>(stamp / 1000000)).FormatISOCombined('_');
        date.Replace(":", "-");
        const auto name = "backup-" + date +
            wxString::Format(".%06d-%010lu.json", int(stamp % 1000000), wxGetProcessId());
        const auto path = directory / fs::u8path(name.utf8_string());
        if (dialogs::WriteIfUnchanged(path, original, std::nullopt)) return path;
        ++stamp;
    }
}

// Keep external-edit detection immediately before commit. Only rotate after a successful save.
inline bool Save(wxWindow* owner, Kind kind, const fs::path& target, const std::string& bytes,
                 const dialogs::Snapshot& expected, const Policy& policy)
{
    std::optional<DirectoryLock> lock(std::in_place, fs::absolute(target).parent_path());
    if (dialogs::ReadSnapshot(target) != expected) return false;
    if (!expected) return dialogs::WriteIfUnchanged(target, bytes, expected);
    if (*expected == bytes) return true;
    if (!policy.enabled) return dialogs::WriteIfUnchanged(target, bytes, expected);

    fs::path backup;
    try {
        backup = Capture(kind, target, *expected);
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("バックアップを作成できないため、上書きを中止しました。\n") + e.what());
    }
    try {
        if (!dialogs::WriteIfUnchanged(target, bytes, expected)) {
            std::error_code ignored;
            fs::remove(backup, ignored);
            return false;
        }
    } catch (...) {
        // Keep the recovery copy if we cannot verify that the original is intact.
        std::error_code ignored;
        try {
            if (dialogs::ReadSnapshot(target) == expected) fs::remove(backup, ignored);
        } catch (const std::exception&) {}
        throw;
    }
    try {
        int keep = policy.generations - 1;
        for (const auto& path : Entries(backup.parent_path())) {
            if (path == backup) continue;
            if (keep) --keep;
            else fs::remove(path);
        }
    } catch (const std::exception& e) {
        lock.reset(); // Never wait for a dialog while holding the save lock.
        feedback::Error(owner, wxS("古いバックアップを整理できません"),
                        wxS("ファイルの保存は完了しました。\n") + wxString::FromUTF8(e.what()),
                        wxS("バックアップ履歴から不要な項目を削除してください。"));
    }
    return true;
}
}
