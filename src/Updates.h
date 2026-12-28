#pragma once

#include "Packages.h"
#include <atomic>
#include <cstdint>
#include <functional>

namespace packages::updates {
enum class Status { Newer, Current, Ahead, Available, Unknown, NoRelease, Failed };

struct Asset {
    std::uint64_t id = 0, size = 0;
    std::string digest;
};

struct Result {
    Item local;
    Status status = Status::NoRelease;
    std::string version, archive, page, details;
    Asset zip, checksum;
    std::string Label() const;
    bool Downloadable() const;
    bool Installable() const;
};

struct Progress {
    std::atomic<bool> cancel{false};
    std::atomic<unsigned> finished{0};
    std::atomic<std::uint64_t> received{0};
    std::atomic<bool> verifying{false};
};

using Fetch = std::function<std::string(const std::string& repository, unsigned page, const Progress&)>;
std::string GitHubReleases(const std::string& repository, unsigned page, const Progress& progress);
std::vector<Result> Check(const Path& root, Progress& progress, const Fetch& fetch = GitHubReleases);

using Sink = std::function<void(const char*, size_t)>;
using Transfer = std::function<void(const std::string&, std::uint64_t, const Progress&, const Sink&)>;
void GitHubAsset(const std::string& repo, std::uint64_t id, const Progress& progress, const Sink& sink);

// A non-empty saveFolder requests export only. Otherwise the caller must
// show Preview() and obtain confirmation before calling Apply().
std::unique_ptr<Installation> Download(const Path& root, const Result& result, Progress& progress,
                                       const Path& saveFolder = {}, const Transfer& transfer = GitHubAsset);
}
