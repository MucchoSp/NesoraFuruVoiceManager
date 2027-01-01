// SPDX-License-Identifier: MIT
#pragma once
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace characters {
using Path = std::filesystem::path;

// The same immutable bytes are inspected, shown to the user and published.
class Archive {
public:
    static Archive Collect(const Path& folder);
    static Archive Open(const Path& file);
    void Write(const Path& file, bool replace) const;
    Path Install(const Path& root) const;

    std::string name, author, version, folder;
    std::vector<std::string> styles, documents, warnings;
    std::vector<std::string> review, cleanedImages;
    std::set<std::string> contacts;
    const std::map<std::string, std::string>& Files() const { return files; }

private:
    std::map<std::string, std::string> files;
    std::set<std::string> ids;
    size_t bytes = 0;
    void Add(const std::string& path, std::string data);
    void Validate(const Path& source = {});
    void CheckIds(const Path& root, const Path& except = {}) const;
};
} // namespace characters
