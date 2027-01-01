#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace packages {
using Path = std::filesystem::path;

// Shared Windows ZIP path checks for software packages and character archives.
std::string ArchiveKey(const std::string& name);
Path ArchiveTarget(const Path& root, const std::string& relative);

struct Item {
    std::string slot, name, version, status, details;
    bool engine = false;
    bool managed = false;
    bool compatible = false;
    Path folder;
    bool filesChecked = false;
};

struct EngineDefaults {
    std::string selected, automatic, warning;
};
std::vector<Item> Scan(const Path& root, EngineDefaults* defaults = nullptr);
void SetDefaultEngine(const Path& root, const std::string& version);
std::string FileSHA256(const Path& path);

enum class Action { Install, Backup, Restore, RepairZip, RepairBackup, Uninstall };

struct BackupInfo {
    std::string id, slot, version, label;
    bool complete;
};
std::vector<BackupInfo> History(const Path& root);

class Installation {
public:
    Installation(const Path& root, const Path& archive);
    Installation(const Path& root, Action action, const std::string& slot, const Path& source = {},
                 const std::string& expectedDigest = {});
    ~Installation();
    Installation(const Installation&) = delete;
    Installation& operator=(const Installation&) = delete;

    const Item& Preview() const;
    Path SavedBackup() const;
    void Apply();
    bool RequiresRestart() const;
    void StartSelfUpdate();

    // Internal second process. Accept only a verified handoff from the running manager.
    static void FinishSelfUpdate(const std::vector<std::wstring>& args);
    static std::string RestartStatus(const std::vector<std::wstring>& args);

private:
    void Commit(const std::function<void()>& afterSwap);
    std::string PlanDigest() const;
    std::string ManagerHash() const;
    struct State;
    std::unique_ptr<State> state;
};
}
