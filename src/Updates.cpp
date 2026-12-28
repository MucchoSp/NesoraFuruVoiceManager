#include "Updates.h"
#include "PackageVersion.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <map>
#include <random>
#include <fstream>
#include <stdexcept>

namespace packages::updates {
namespace {
using Json = nlohmann::json;
using Numbers = std::vector<unsigned>;

struct Source {
    std::string slot, repo;
};

const Source sources[] = {
    {"manager", "NesoraFuruVoiceManager"},
    {"voice-maker", "NesoraFuruVoiceMaker"},
    {"prosody-maker", "NesoraFuruProsodyMaker"},
    {"engine", "NesoraFuru"}
};

bool Applies(const Source& source, const Item& item)
{
    if (source.slot == "engine") return item.engine || item.slot.rfind("dictionary/", 0) == 0;
    return source.slot == item.slot;
}

Numbers Number(const Item& item, const std::string& version)
{
    return Version(version, item.engine ? "0-4." : "");
}

struct Candidate {
    std::string version, archive, tag, date;
    Numbers number;
    Asset zip, checksum;
};

void Require(bool condition)
{
    if (!condition) throw std::runtime_error("GitHub のリリース情報を読み取れません。");
}

std::string ArchiveName(const Source& source, const Item& item, const std::string& version)
{
    if (item.slot.rfind("dictionary/", 0) == 0)
        return "NesoraFuru-Dictionary-" + item.slot.substr(11) + "-" + version + ".zip";
    return (item.engine ? "NesoraFuru-Engine-" : source.repo + "-") + version + "-win-x64.zip";
}

// Treat asset names only as hints. Installation always inspects the actual ZIP.
void Consider(const Source& source, const Item& item, const Json& release,
              const std::map<std::string, Asset>& files, Candidate& best)
{
    const auto pattern = ArchiveName(source, item, "#");
    const auto prefix = pattern.substr(0, pattern.find('#'));
    const auto suffix = pattern.substr(prefix.size() + 1);
    for (const auto& [name, asset] : files) {
        if (name.size() <= prefix.size() + suffix.size() || name.rfind(prefix, 0) != 0 ||
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
        const auto version = name.substr(prefix.size(), name.size() - prefix.size() - suffix.size());
        const auto number = Number(item, version);
        if (number.empty() || number <= best.number) continue;
        const auto tag = release.at("tag_name").get<std::string>();
        Require(!tag.empty() && tag.size() <= 1024 && tag.find_first_of("\r\n\t") == std::string::npos);
        const auto published = release.at("published_at").get<std::string>();
        Require(published.size() >= 10);
        const auto sidecar = files.find(name + ".sha256");
        best = {version, name, tag, published.substr(0, 10), number, asset,
                sidecar == files.end() ? Asset{} : sidecar->second};
    }
}

// Build a browser URL from our fixed repository and a single encoded tag.
// Never open html_url, asset URLs or a link supplied by a package.
std::string ReleasePage(const Source& source, const std::string& tag = {})
{
    auto url = "https://github.com/MucchoSp/" + source.repo + "/releases";
    if (tag.empty() || tag == "." || tag == "..") return url;
    url += "/tag/";
    const char* hex = "0123456789ABCDEF";
    for (unsigned char c : tag) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') url += char(c);
        else {
            url += '%';
            url += hex[c >> 4];
            url += hex[c & 15];
        }
    }
    return url;
}

void Compare(Result& result, const Source& source, const Candidate& candidate)
{
    const auto& item = result.local;
    result.page = ReleasePage(source, candidate.tag);
    if (candidate.number.empty()) {
        result.details = "対象の個別 ZIP が正式リリースにありません。";
        return;
    }
    result.version = candidate.version;
    result.archive = candidate.archive;
    result.zip = candidate.zip;
    result.checksum = candidate.checksum;
    result.details = candidate.date + " 公開　" + candidate.tag + "\n" + result.archive;
    result.details += candidate.checksum.size ? "\n照合用 .sha256 あり" : "\n照合用 .sha256 なし";
    const auto installed = Number(item, item.version);
    if (item.status == "未導入") result.status = Status::Available;
    else if (installed.empty() || item.status == "管理情報エラー") {
        result.status = Status::Unknown;
        result.details += "\n管理情報から導入版を特定できません。";
    } else if (candidate.number > installed) result.status = Status::Newer;
    else if (candidate.number < installed) result.status = Status::Ahead;
    else result.status = Status::Current;
    if (item.engine) result.details += "\n導入版は既定版に関係なく、一覧にある最も新しい版です。旧版と共存できます。";
    if (item.status == "変更あり" || item.status == "ファイル不足")
        result.details += "\n導入済みのファイルに差異があります。更新前に修復してください。";
    if (item.status == "未管理") result.details += "\n未管理のため、既存ファイルは自動で置き換えられません。";
}

void ReadSource(const Source& source, std::vector<Result>& results, const Fetch& fetch, Progress& progress)
{
    std::map<std::string, Candidate> candidates;
    for (unsigned page = 1; ; ++page) {
        if (progress.cancel) return;
        if (page > 5) throw std::runtime_error("公開履歴が確認上限を超えました。公開ページをご確認ください。");
        const auto body = fetch(source.repo, page, progress);
        if (progress.cancel) return;
        const auto releases = Json::parse(body, [](int depth, Json::parse_event_t, Json&) {
            Require(depth <= 32);
            return true;
        });
        Require(releases.is_array() && releases.size() <= 100);
        for (const auto& release : releases) {
            if (release.at("draft").get<bool>() || release.at("prerelease").get<bool>()) continue;
            const auto& assets = release.at("assets");
            Require(assets.is_array());
            std::map<std::string, Asset> files;
            for (const auto& asset : assets) {
                if (asset.at("state") == "uploaded" && asset.at("size").is_number_unsigned() && asset.at("size") > 0) {
                    Asset data;
                    data.size = asset.at("size").get<std::uint64_t>();
                    if (asset.contains("id") && asset.at("id").is_number_unsigned())
                        data.id = asset.at("id").get<std::uint64_t>();
                    if (asset.contains("digest") && !asset.at("digest").is_null())
                        data.digest = asset.at("digest").get<std::string>();
                    Require(files.emplace(asset.at("name").get<std::string>(), data).second);
                }
            }
            for (const auto& result : results)
                Consider(source, result.local, release, files, candidates[result.local.slot]);
        }
        if (releases.size() < 100) break;
    }
    for (auto& result : results) Compare(result, source, candidates[result.local.slot]);
}
} // namespace

std::string Result::Label() const
{
    switch (status) {
        case Status::Newer: return local.engine ? "新版を追加可能" : "更新あり";
        case Status::Current: return "公開版と同じ";
        case Status::Ahead: return "公開版より新しい";
        case Status::Available: return "新規導入可能";
        case Status::Unknown: return "比較できません";
        case Status::NoRelease: return "公開版なし";
        default: return "確認失敗";
    }
}

std::vector<Result> Check(const Path& root, Progress& progress, const Fetch& fetch)
{
    const auto inventory = Scan(root);
    std::vector<Result> all;
    for (const auto& source : sources) {
        if (progress.cancel) return {};
        std::vector<Result> group;
        bool includedEngine = false;
        for (const auto& item : inventory) {
            if (!Applies(source, item)) continue;
            // Scan orders installed engines by descending numeric version.
            if (item.engine && includedEngine) continue;
            includedEngine |= item.engine;
            group.push_back(Result{item});
        }
        std::string error;
        try {
            ReadSource(source, group, fetch, progress);
        } catch (const Json::exception&) {
            error = "GitHub のリリース情報が不正です。";
        } catch (const std::exception& e) {
            error = e.what();
        }
        if (progress.cancel) return {};
        for (auto& result : group) {
            if (!error.empty()) {
                result.status = Status::Failed;
                result.details = error;
                result.page = ReleasePage(source);
            }
            all.push_back(std::move(result));
        }
        ++progress.finished;
    }
    return all;
}
namespace {
bool ValidDigest(const std::string& digest)
{
    return digest.size() == 64 && digest.find_first_not_of("0123456789abcdef") == std::string::npos;
}

bool ValidAsset(const Asset& asset, std::uint64_t limit)
{
    return asset.id && asset.size && asset.size <= limit &&
           (asset.digest.empty() || (asset.digest.rfind("sha256:", 0) == 0 && ValidDigest(asset.digest.substr(7))));
}

struct Workspace {
    Path path;
    Workspace()
    {
        std::random_device random;
        path = std::filesystem::temp_directory_path() /
               ("NesoraDownload-" + std::to_string(random()) + "-" + std::to_string(random()));
        if (!std::filesystem::create_directory(path)) throw std::runtime_error("ダウンロード用の一時フォルダーを作成できません。");
    }
    ~Workspace()
    {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};

void Continue(const Progress& progress)
{
    if (progress.cancel) throw std::runtime_error("ダウンロードを中止しました。");
}

void Export(const Path& path, const Path& zip, const Path& checksum, const std::string& digest)
{
    namespace fs = std::filesystem;
    const auto sidecar = Path(path).concat(L".sha256");
    if (fs::exists(path) || fs::exists(sidecar))
        throw std::runtime_error("同名の ZIP または照合ファイルがあります。別の保存先を選んでください。");
    bool copied = false, copiedZip = false;
    try {
        copied = fs::copy_file(checksum, sidecar);
        copiedZip = fs::copy_file(zip, path);
        if (!copied || !copiedZip || FileSHA256(path) != digest || FileSHA256(sidecar) != FileSHA256(checksum))
            throw std::runtime_error("保存したファイルを照合できません。");
    } catch (...) {
        std::error_code ignored;
        if (copiedZip) fs::remove(path, ignored);
        if (copied) fs::remove(sidecar, ignored);
        throw;
    }
}
} // namespace

bool Result::Downloadable() const
{
    return status != Status::Failed && status != Status::NoRelease && !archive.empty() &&
           ValidAsset(zip, 1024ULL * 1024 * 1024) && ValidAsset(checksum, 4096) && zip.id != checksum.id;
}

bool Result::Installable() const
{
    if (!Downloadable()) return false;
    if (status == Status::Available) return true;
    if (local.status == "未管理") return status == Status::Unknown || status == Status::Newer || status == Status::Current;
    return status == Status::Newer && (local.engine || local.status == "導入済み");
}

std::unique_ptr<Installation> Download(const Path& root, const Result& result, Progress& progress,
                                       const Path& saveFolder, const Transfer& transfer)
{
    const bool save = !saveFolder.empty();
    if (!result.Downloadable() || (!save && !result.Installable()))
        throw std::runtime_error("この項目はオンラインで処理できません。公開情報を再確認してください。");
    const auto source = std::find_if(std::begin(sources), std::end(sources),
                                     [&](const Source& s) { return Applies(s, result.local); });
    Require(source != std::end(sources) && !Number(result.local, result.version).empty());
    Require(ArchiveName(*source, result.local, result.version) == result.archive &&
            result.archive.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == std::string::npos);
    const auto repo = "MucchoSp/" + source->repo;
    const auto slot = result.local.engine ? "engine/" + result.version : result.local.slot;
    Workspace temp;
    const auto zip = temp.path / result.archive;
    const auto checksum = Path(zip).concat(L".sha256");
    auto receive = [&](const Asset& asset, const Path& path) {
        Continue(progress);
        std::ofstream output(path, std::ios::binary);
        std::uint64_t received = 0;
        transfer(repo, asset.id, progress, [&](const char* data, size_t bytes) {
            Continue(progress);
            if (bytes > asset.size - received) throw std::runtime_error("配布ファイルが公開サイズを超えています。");
            if (!output.write(data, bytes)) throw std::runtime_error("一時ファイルに書き込めません。空き容量を確認してください。");
            received += bytes;
            progress.received += bytes;
        });
        output.close();
        Continue(progress);
        if (!output || received != asset.size) throw std::runtime_error("取得したファイルのサイズが一致しません。");
        if (!asset.digest.empty() && "sha256:" + FileSHA256(path) != asset.digest)
            throw std::runtime_error("GitHub が示す SHA-256 と一致しません。");
    };

    receive(result.checksum, checksum);
    std::ifstream input(checksum, std::ios::binary);
    std::string line(std::istreambuf_iterator<char>(input), {});
    if (!line.empty() && line.back() == '\n') line.pop_back();
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const auto digest = line.substr(0, 64);
    if (!ValidDigest(digest) || line != digest + "  " + result.archive)
        throw std::runtime_error("照合ファイルの形式または対象の ZIP 名が一致しません。");
    if (!result.zip.digest.empty() && result.zip.digest != "sha256:" + digest)
        throw std::runtime_error("公開された ZIP と照合ファイルの SHA-256 が異なります。");
    receive(result.zip, zip);
    progress.verifying = true;
    // Export verifies against an empty installation, even for a running manager.
    auto operation = std::make_unique<Installation>(save ? temp.path : root, Action::Install, slot, zip, digest);
    if (operation->Preview().version != result.version)
        throw std::runtime_error("ZIP 内のパッケージの版と公開版が一致しません。");
    Continue(progress);
    if (!save) return operation;
    Export(saveFolder / result.archive, zip, checksum, digest);
    return {};
}
}
