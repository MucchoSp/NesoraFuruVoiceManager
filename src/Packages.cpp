#include "Packages.h"
#include "SelfUpdate.h"
#define NOMINMAX
#include <windows.h>
#include <nlohmann/json.hpp>
#include <NesoraEngineSelection.h>
#include <unzip.h>
#include <iowin32.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include "PackageVersion.h"
#include <cctype>
#include <cstdio>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>

namespace packages {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
using Bytes = std::uintmax_t;
constexpr Bytes MiB = 1024 * 1024;
constexpr Bytes MaxRecord = 2 * MiB;
const std::map<std::string, std::string> apps{
    {"manager", "NesoraVoiceManager.exe"},
    {"voice-maker", "applications/VoiceMaker/NesoraFuruVoiceMaker.exe"},
    {"prosody-maker", "applications/ProsodyMaker/NesoraFuruProsodyMaker.exe"}
};
const std::string dictionary = "open_jtalk_dic_utf_8-1.11";
const std::vector<std::string> dictionaryFiles{
    "COPYING", "char.bin", "left-id.def", "matrix.bin", "pos-id.def",
    "rewrite.def", "right-id.def", "sys.dic", "unk.dic"
};

void Check(bool valid, const std::string& reason)
{
    if (!valid) throw std::runtime_error(reason);
}

bool Starts(const std::string& text, const std::string& prefix)
{
    return text.compare(0, prefix.size(), prefix) == 0;
}

std::string Lower(const std::string& value)
{
    auto name = fs::u8path(value).wstring();
    if (!name.empty()) CharLowerBuffW(name.data(), static_cast<DWORD>(name.size()));
    return Path(name).u8string();
}

std::string Name(const std::string& slot)
{
    if (slot == "manager") return "ボイスマネージャー";
    if (slot == "voice-maker") return "声制作器";
    if (slot == "prosody-maker") return "韻律制作器";
    if (Starts(slot, "engine/")) return "音諳ふる 本体";
    if (Starts(slot, "dictionary/")) return "Open JTalk 辞書 " + slot.substr(slot.find_last_of('-') + 1);
    return slot;
}

bool IsDictionary(const std::string& id) { return !Version(id, "open_jtalk_dic_utf_8-", 2).empty(); }
bool IsEngine(const std::string& v) { return !Version(v, "0-4.").empty(); }

void ValidatePath(const std::string& name)
{
    Check(!name.empty() && name.size() <= 768 &&
          MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), int(name.size()), nullptr, 0) && name.find_first_of("\\:*?\"<>|~") == std::string::npos &&
          std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 32; }),
          "使用できないファイル名が含まれています。");
    for (size_t start = 0; ; ) {
        const auto slash = name.find('/', start);
        const auto part = name.substr(start, slash - start);
        auto stem = Lower(part.substr(0, part.find('.')));
        while (!stem.empty() && stem.back() == ' ') stem.pop_back();
        const auto device = stem.size() > 3 ? stem.substr(3) : "";
        Check(!part.empty() && part.back() != '.' && part.back() != ' ' &&
              stem != "con" && stem != "prn" && stem != "aux" && stem != "nul" &&
              stem != "conin$" && stem != "conout$" &&
              !((Starts(stem, "com") || Starts(stem, "lpt")) &&
                ((device.size() == 1 && isdigit((unsigned char)device[0])) ||
                 device == "¹" || device == "²" || device == "³")),
              "使用できないパスです。\n" + name);
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
}

// Check every existing component, including Windows junctions. No paths from
// the archive are ever passed to the filesystem before validating ownership.
Path Target(const Path& root, const std::string& relative)
{
    ValidatePath(relative);
    auto current = root;
    for (const auto& part : fs::u8path(relative)) {
        current /= part;
        const auto attributes = GetFileAttributesW(current.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            const auto error = GetLastError();
            Check(error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND,
                  "保存先を確認できません。\n" + relative);
        } else {
            Check(!(attributes & FILE_ATTRIBUTE_REPARSE_POINT), "リンク先は変更できません。\n" + relative);
        }
    }
    return current;
}

std::string Read(const Path& path, Bytes maxSize = MaxRecord)
{
    Check(fs::is_regular_file(path) && fs::file_size(path) <= maxSize, "ファイルを確認できません。\n" + path.u8string());
    std::ifstream file(path, std::ios::binary);
    std::string text(static_cast<size_t>(fs::file_size(path)), '\0');
    Check(bool(file.read(text.data(), text.size())), "ファイルを読み取れません。\n" + path.u8string());
    return text;
}

std::string HashStream(std::istream& file, const std::string& label)
{
    struct Handles {
        BCRYPT_ALG_HANDLE algorithm{};
        BCRYPT_HASH_HANDLE hash{};
        ~Handles() {
            if (hash) BCryptDestroyHash(hash);
            if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
        }
    } h;
    const char* error = "SHA-256 の計算に失敗しました。";
    Check(BCryptOpenAlgorithmProvider(&h.algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
          BCryptCreateHash(h.algorithm, &h.hash, nullptr, 0, nullptr, 0, 0) >= 0, error);
    std::array<UCHAR, 65536> buffer;
    while (file) {
        file.read(reinterpret_cast<char*>(buffer.data()), buffer.size());
        if (file.gcount()) Check(BCryptHashData(h.hash, buffer.data(), static_cast<ULONG>(file.gcount()), 0) >= 0, error);
    }
    Check(file.eof() && !file.bad(), "読み込みに失敗しました。\n" + label);
    UCHAR digest[32];
    Check(BCryptFinishHash(h.hash, digest, sizeof(digest), 0) >= 0, error);
    const char* hex = "0123456789abcdef";
    std::string result;
    for (unsigned char x : digest) {
        result += hex[x >> 4];
        result += hex[x & 15];
    }
    return result;
}

std::string Hash(const Path& path)
{
    std::ifstream file(path, std::ios::binary);
    return HashStream(file, path.u8string());
}

Json Parse(const std::string& text)
{
    Check(text.size() <= MaxRecord && !Starts(text, "\xef\xbb\xbf"), "管理 JSON は BOM なしの UTF-8 で指定してください。");
    std::vector<std::set<std::string>> keys;
    auto value = Json::parse(text, [&](int depth, Json::parse_event_t event, Json& item) {
        Check(depth <= 24, "管理 JSON の階層が深すぎます。");
        if (event == Json::parse_event_t::object_start) keys.emplace_back();
        if (event == Json::parse_event_t::key)
            Check(keys.back().insert(item.get<std::string>()).second, "管理 JSON のキーが重複しています。");
        if (event == Json::parse_event_t::object_end) keys.pop_back();
        return true;
    });
    Check(value.is_object(), "JSON の最上位にはオブジェクトが必要です。");
    return value;
}

struct File {
    Bytes size;
    std::string sha;
    bool operator==(const File& other) const { return size == other.size && sha == other.sha; }
    bool Matches(const Path& path) const {
        return fs::is_regular_file(path) && fs::file_size(path) == size && Hash(path) == sha;
    }
};
struct Record {
    std::string slot, version;
    std::map<std::string, File> files;
    Json requirements;
    std::string PathName() const { return "packages/" + slot + ".json"; }
};

Record Decode(const std::string& text, const std::string& location)
{
    const auto json = Parse(text);
    const auto id = json.at("id").get<std::string>();
    const auto v = json.at("version").get<std::string>();
    const bool dict = id == "dictionary";
    const bool engine = id == "engine";
    Check(json.size() == (dict ? 7 : 6) && json.at("formatVersion").is_number_integer() &&
          json.at("formatVersion") == 1 && json.at("platform") == (dict ? "any" : "win-x64") &&
          (engine ? IsEngine(v) : !Version(v).empty()), "未対応のパッケージ形式・対象環境・版です。");
    Record record{id, v, {}, json.at("requires")};
    std::set<std::string> required;
    if (engine) {
        record.slot += "/" + v;
        required = {"nesora/" + v + "/manifest.json", "nesora/" + v + "/NesoraFuruLib.dll"};
    } else if (dict) {
        const auto data = json.at("dictionaryId").get<std::string>();
        Check(IsDictionary(data), "辞書 ID が不正です。");
        record.slot += "/" + data;
        for (const auto& name : dictionaryFiles) required.insert("dictionaries/" + data + "/" + name);
    } else {
        Check(apps.count(id) != 0, "対象外のパッケージです。キャラクターは手動で導入してください。");
        required.insert(apps.at(id));
        if (id == "manager") required.insert("README.txt");
    }
    Check(location == record.PathName(), "管理 JSON の配置と内容が一致しません。");
    const auto& req = record.requirements;
    if (id == "voice-maker" || id == "prosody-maker") {
        const auto& preview = req.at("preview");
        const auto& e = preview.at("engine");
        Check(req.size() == 1 && preview.size() == 2 && e.size() == 4 &&
              IsDictionary(preview.at("dictionaryId").get<std::string>()) &&
              IsEngine(e.at("minimumVersion").get<std::string>()) &&
              e.at("abiVersion").is_number_unsigned() && e.at("abiVersion") > 0 &&
              e.at("voiceFormatVersion").is_number_unsigned() && e.at("voiceFormatVersion") > 0 &&
              e.at("features").is_array() && !e.at("features").empty(), "試聴の依存条件が不正です。");
        std::set<std::string> features;
        for (const auto& feature : e.at("features")) {
            const auto key = feature.get<std::string>();
            Check(!key.empty() && isalpha((unsigned char)key[0]) &&
                  key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") == std::string::npos
                  && features.insert(key).second, "本体の機能指定が不正です。");
        }
    } else Check(req.is_object() && req.empty(), "パッケージの依存条件が不正です。");

    std::set<std::string> seen;
    const std::string controls = "applications/VoiceMaker/abstract-controls/";
    bool hasControls = false;
    Check(json.at("files").is_array() && json.at("files").size() <= 2048, "ファイル一覧が不正です。");
    for (const auto& entry : json.at("files")) {
        const auto name = entry.at("path").get<std::string>();
        ValidatePath(name);
        const bool control = id == "voice-maker" && Starts(name, controls) &&
            name.find('/', controls.size()) == std::string::npos && fs::u8path(name).extension() == ".json";
        hasControls |= control;
        Check(required.count(name) || control || (id == "manager" && Starts(name, "docs/")) ||
              Starts(name, "licenses/" + record.slot + "/"), "対象外のファイルが指定されています。\n" + name);
        const auto sha = entry.at("sha256").get<std::string>();
        Check(entry.size() == 3 && entry.at("size").is_number_unsigned() && sha.size() == 64 &&
              sha.find_first_not_of("0123456789abcdef") == std::string::npos && seen.insert(Lower(name)).second,
              "重複または不正なファイル情報です。\n" + name);
        record.files.emplace(name, File{entry.at("size").get<Bytes>(), sha});
    }
    for (const auto& name : required)
        Check(record.files.count(name) != 0, "必須ファイルがありません。\n" + name);
    Check(id != "voice-maker" || hasControls, "標準の編集定義がありません。");
    return record;
}

Json Manifest(const Path& file, const std::string& version)
{
    const auto m = Parse(Read(file));
    Check(m.at("id") == "NesoraFuru" && m.at("version") == version &&
          m.at("library") == "NesoraFuruLib.dll" && m.at("abiVersion").is_number_unsigned() &&
          m.at("abiVersion") > 0 && m.at("features").is_array() && m.at("voiceFormatVersions").is_array(),
          "本体の manifest.json とパッケージが一致しません。");
    for (const auto& f : m.at("features")) Check(f.is_string(), "本体の機能指定が不正です。");
    for (const auto& v : m.at("voiceFormatVersions")) Check(v.is_number_unsigned(), "声の形式指定が不正です。");
    return m;
}

// Inspect metadata only. Never load an executable or DLL from a selected ZIP.
struct Inventory {
    std::map<std::string, Record> makers;
    std::map<std::string, Json> engines;
    std::set<std::string> dictionaries;
    std::vector<Item> items;

    std::string PreviewInfo(const Record& r) const {
        if (r.requirements.empty()) return {};
        const auto& preview = r.requirements.at("preview");
        const auto& e = preview.at("engine");
        const auto minimum = e.at("minimumVersion").get<std::string>();
        const auto id = preview.at("dictionaryId").get<std::string>();
        bool found = false;
        for (const auto& [version, m] : engines) {
            if (Version(version, "0-4.") < Version(minimum, "0-4.") || m.at("abiVersion") != e.at("abiVersion")) continue;
            auto has = [&](const char* key, const Json& value) {
                const auto& list = m.at(key);
                return std::find(list.begin(), list.end(), value) != list.end();
            };
            if (has("voiceFormatVersions", e.at("voiceFormatVersion")) &&
                std::all_of(e.at("features").begin(), e.at("features").end(),
                            [&](const Json& f) { return has("features", f); })) {
                found = true;
                break;
            }
        }
        if (found && dictionaries.count(id)) return "\n試聴に必要な本体と辞書が揃っています。";
        std::string warning = "\n編集は可能です。試聴には次のものが必要です。";
        if (!found) warning += "\n・対応する本体 " + minimum + " 以上（ABI " + e.at("abiVersion").dump() +
                               "、声形式 " + e.at("voiceFormatVersion").dump() + "、" + e.at("features").dump() + "）";
        if (!dictionaries.count(id)) warning += "\n・辞書 " + id;
        return warning;
    }
};

Inventory Inspect(const Path& root)
{
    Check(root.is_absolute() && fs::is_directory(root), "導入先のフォルダーを確認してください。");
    Inventory result;
    std::set<std::string> slots{"dictionary/" + dictionary};
    for (const auto& [app, path] : apps) slots.insert(app);
    for (const std::string type : {"dictionary", "engine"}) {
        for (bool records : {false, true}) {
            const auto dir = Target(root, records ? "packages/" + type :
                                    (type == "engine" ? "nesora" : "dictionaries"));
            if (!fs::is_directory(dir)) continue;
            for (const auto& entry : fs::directory_iterator(dir)) {
                const auto file = entry.path().filename();
                if (records && file.extension() != ".json") continue;
                const auto id = (records ? file.stem() : file).u8string();
                if (type == "engine" ? IsEngine(id) : IsDictionary(id)) slots.insert(type + "/" + id);
            }
        }
    }
    for (const auto& slot : slots) {
        const bool engine = Starts(slot, "engine/");
        const bool dict = Starts(slot, "dictionary/");
        const auto id = slot.substr(slot.find('/') + 1);
        const auto location = "packages/" + slot + ".json";
        const auto path = engine ? "nesora/" + id : dict ? "dictionaries/" + id : apps.at(slot);
        Item item{slot, Name(slot), engine ? id : "", "未導入", path, engine};
        try {
            const auto target = Target(root, path);
            item.folder = engine || dict ? target : target.parent_path();
            const auto info = Target(root, location);
            if (fs::exists(info)) {
                const auto r = Decode(Read(info), location);
                item.managed = true;
                item.version = r.version;
                item.status = "導入済み";
                item.details += "\n" + location;
                for (const auto& [name, file] : r.files) {
                    const auto target = Target(root, name);
                    if (!file.Matches(target)) {
                        item.status = fs::exists(target) ? "変更あり" : "ファイル不足";
                        item.details += "\n" + item.status + "　" + name;
                    }
                }
                if (!r.requirements.empty()) result.makers.emplace(slot, r);
            } else if (engine ? (fs::exists(Target(root, path + "/NesoraFuruLib.dll")) ||
                                 fs::exists(Target(root, path + "/manifest.json"))) :
                       dict ? std::any_of(dictionaryFiles.begin(), dictionaryFiles.end(),
                            [&](const auto& file) { return fs::exists(Target(root, path + "/" + file)); }) :
                       fs::exists(Target(root, path))) {
                item.status = "未管理";
                item.details += "\n管理情報がありません。既存ファイルは上書きしません。";
            }
            if (item.status == "導入済み" || item.status == "未管理") {
                if (engine) {
                    Check(fs::is_regular_file(Target(root, path + "/NesoraFuruLib.dll")), "本体 DLL が見つかりません。");
                    auto m = Manifest(Target(root, path + "/manifest.json"), id);
                    item.details += "\nABI " + m.at("abiVersion").dump() + "　声形式 " + m.at("voiceFormatVersions").dump() +
                                    "\n機能 " + m.at("features").dump();
                    item.compatible = nesora::maker::Compatible(m, id, "NesoraFuruLib.dll");
                    result.engines.emplace(id, std::move(m));
                } else if (dict) {
                    for (const auto& name : dictionaryFiles)
                        Check(fs::is_regular_file(Target(root, path + "/" + name)), "辞書ファイルがありません。\n" + name);
                    result.dictionaries.insert(id);
                }
                item.filesChecked = true;
            }
        } catch (const std::exception& e) {
            if (item.status != "未管理") item.status = "管理情報エラー";
            item.details += std::string("\n確認できません。") + e.what();
        }
        if (engine && item.status == "未導入") continue;
        if (item.status == "未導入") item.folder.clear();
        result.items.push_back(std::move(item));
    }
    for (auto& item : result.items)
        if (result.makers.count(item.slot)) item.details += result.PreviewInfo(result.makers.at(item.slot));
    std::stable_sort(result.items.begin(), result.items.end(), [](const Item& a, const Item& b) {
        if (a.engine != b.engine) return !a.engine;
        if (a.engine) return Version(a.version, "0-4.") > Version(b.version, "0-4.");
        const auto rank = [](const std::string& id) {
            if (id == "manager") return 0;
            if (id == "voice-maker") return 1;
            if (id == "prosody-maker") return 2;
            return 3;
        };
        return rank(a.slot) < rank(b.slot);
    });
    if (std::none_of(result.items.begin(), result.items.end(), [](const auto& item) { return item.engine; }))
        result.items.push_back({"engine", "音諳ふる 本体", "", "未導入", "nesora/", true});
    return result;
}

using Staged = std::map<std::string, Path>;

// Keep ZIP member names as keys only. Extract into inert, numbered files.
Record Unpack(const Path& zip, const Path& temp, Staged& staged)
{
    zlib_filefunc64_def callbacks{};
    fill_win32_filefunc64W(&callbacks);
    struct Archive {
        unzFile handle;
        ~Archive() { if (handle) unzClose(handle); }
    } archive{unzOpen2_64(zip.c_str(), &callbacks)};
    auto handle = archive.handle;
    unz_global_info64 info{};
    Check(handle && unzGetGlobalInfo64(handle, &info) == UNZ_OK && info.number_entry > 0 &&
          info.number_entry <= 2049 && unzGoToFirstFile(handle) == UNZ_OK, "個別 ZIP を読み取れません。");
    std::string record;
    Bytes remaining = 1024 * MiB;
    std::set<std::string> paths;
    for (size_t i = 0; i < info.number_entry; ++i) {
        unz_file_info64 entry{};
        char raw[769]{};
        Check((!i || unzGoToNextFile(handle) == UNZ_OK) &&
              unzGetCurrentFileInfo64(handle, &entry, raw, sizeof(raw), nullptr, 0, nullptr, 0) == UNZ_OK &&
              entry.size_filename < sizeof(raw), "ZIP 内のファイル名を確認できません。");
        const std::string name(raw, entry.size_filename);
        Check(!Starts(name, "NesoraFuru/") && name != "bundle.json", "全部入りは初回用です。更新には個別 ZIP を選んでください。");
        ValidatePath(name);
        const auto type = (entry.external_fa >> 16) & 0170000;
        Check((!type || type == 0100000) && !(entry.external_fa & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))
              && !(entry.flag & 1) && paths.insert(Lower(name)).second, "リンク、暗号化、重複など未対応の項目があります。\n" + name);
        if (Starts(name, "packages/")) {
            Check(record.empty() && entry.uncompressed_size <= MaxRecord, "個別 ZIP の管理 JSON は1個だけ必要です。");
            record = name;
        }
        Check(entry.uncompressed_size <= remaining && unzOpenCurrentFile(handle) == UNZ_OK, "展開できません。\n" + name);
        remaining -= entry.uncompressed_size;
        const auto path = temp / std::to_string(i);
        std::ofstream output(path, std::ios::binary);
        std::array<char, 65536> buffer;
        Bytes size = 0;
        for (;;) {
            const auto n = unzReadCurrentFile(handle, buffer.data(), static_cast<unsigned>(buffer.size()));
            Check(n >= 0 && (size += n) <= entry.uncompressed_size, "ZIP が破損しています。");
            if (!n) break;
            Check(bool(output.write(buffer.data(), n)), "作業ファイルに書き込めません。空き容量をご確認ください。");
        }
        output.close();
        Check(output && size == entry.uncompressed_size && unzCloseCurrentFile(handle) == UNZ_OK, "展開に失敗しました。\n" + name);
        staged.emplace(name, path);
    }
    Check(!record.empty(), "管理 JSON がありません。音諳ふるの個別 ZIP を選んでください。");
    auto r = Decode(Read(staged.at(record)), record);
    Check(staged.size() == r.files.size() + 1, "管理情報と ZIP のファイル数が一致しません。");
    for (const auto& [name, file] : r.files) {
        Check(staged.count(name) && file.Matches(staged.at(name)), "ZIP のサイズまたは SHA-256 が一致しません。\n" + name);
        for (auto slash = name.find('/'); slash != std::string::npos; slash = name.find('/', slash + 1))
            Check(!paths.count(Lower(name.substr(0, slash))), "ファイルとフォルダーの名前が重複しています。");
    }
    if (Starts(r.slot, "engine/")) Manifest(staged.at("nesora/" + r.version + "/manifest.json"), r.version);
    return r;
}

using Files = std::map<std::string, File>;
const std::string backupDir = ".package-backups";

struct Snapshot {
    Record record;
    std::string data;
    Files actual; // Absence from this map means the managed file was missing.

    bool Complete() const { return actual == record.files; }
    std::string Summary() const {
        const auto missing = record.files.size() - actual.size();
        size_t modified = 0;
        for (const auto& [name, file] : actual)
            if (!(file == record.files.at(name))) ++modified;
        return Complete() ? "配布時と一致" :
            "変更 " + std::to_string(modified) + " 件、欠落 " + std::to_string(missing) + " 件";
    }
};

std::string Location(const std::string& slot)
{
    Check(apps.count(slot) || (Starts(slot, "engine/") && IsEngine(slot.substr(7))) ||
          (Starts(slot, "dictionary/") && IsDictionary(slot.substr(11))), "管理対象を選んでください。");
    return "packages/" + slot + ".json";
}

Snapshot Current(const Path& root, const std::string& slot)
{
    Snapshot snap;
    const auto location = Location(slot);
    const auto meta = Target(root, location);
    if (!fs::exists(meta)) return snap;
    snap.data = Read(meta);
    snap.record = Decode(snap.data, location);
    for (const auto& [name, expected] : snap.record.files) {
        const auto path = Target(root, name);
        if (!fs::exists(path)) continue;
        Check(fs::is_regular_file(path), "通常ファイル以外は操作できません。\n" + name);
        snap.actual.emplace(name, File{fs::file_size(path), Hash(path)});
    }
    return snap;
}

bool Repair(Action action)
{
    return action == Action::RepairZip || action == Action::RepairBackup;
}

std::string Reason(Action action)
{
    switch (action) {
        case Action::Install: return "更新前";
        case Action::Backup: return "手動";
        case Action::Restore: return "復元前";
        case Action::Uninstall: return "アンインストール前";
        default: return "修復前";
    }
}

std::string NewId()
{
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char stamp[64];
    snprintf(stamp, sizeof(stamp), "%04u%02u%02u-%02u%02u%02u-%03u-%08x",
             time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond,
             time.wMilliseconds, std::random_device{}());
    return stamp;
}

void Write(const Path& path, const std::string& text)
{
    std::ofstream output(path, std::ios::binary);
    output.write(text.data(), text.size());
    output.close();
    Check(bool(output), "バックアップを書き込めません。空き容量を確認してください。");
}

void CopyChecked(const Path& source, const Path& dest, const File& expected)
{
    Check(fs::is_regular_file(source) && fs::file_size(source) == expected.size &&
          fs::copy_file(source, dest) && expected.Matches(dest),
          "ファイルのサイズまたは SHA-256 が一致しません。\n" + source.u8string());
}

// Store bytes under numbered names. Only Decode's validated package record
// may supply destination paths. Never use a backup directory as an install tree.
void SaveSnapshot(const Path& root, const Path& dest, const Snapshot& snap, Action action)
{
    Check(fs::create_directory(dest), "バックアップ用の作業場所を作成できません。");
    Write(dest / "package.json", snap.data);
    Json files = Json::array();
    for (const auto& [name, expected] : snap.record.files) {
        if (!snap.actual.count(name)) {
            files.push_back(nullptr);
            continue;
        }
        const auto& file = snap.actual.at(name);
        CopyChecked(Target(root, name), dest / std::to_string(files.size()), file);
        files.push_back({{"size", file.size}, {"sha256", file.sha}});
    }
    Json index{{"formatVersion", 1}, {"slot", snap.record.slot}, {"reason", Reason(action)},
               {"recordHash", Hash(dest / "package.json")}, {"files", files}};
    Write(dest / "backup.json", index.dump(2));
    Write(dest / "backup.sha256", Hash(dest / "backup.json"));
}

Snapshot OpenSnapshot(const Path& root, const std::string& id, BackupInfo& info,
                      Staged* staged = nullptr, const Path& temp = {})
{
    Check(id.size() == 28 && id.find_first_not_of("0123456789abcdef-") == std::string::npos,
          "バックアップ ID が不正です。");
    const auto base = backupDir + "/" + id + "/";
    auto source = [&](const std::string& name) { return Target(root, base + name); };
    const auto index = source("backup.json");
    const auto meta = source("package.json");
    const auto doc = Parse(Read(index));
    Check(Read(source("backup.sha256"), 64) == Hash(index) &&
          doc.size() == 5 && doc.at("formatVersion").is_number_integer() && doc.at("formatVersion") == 1 &&
          doc.at("recordHash") == Hash(meta), "バックアップの管理情報を確認できません。");
    const auto slot = doc.at("slot").get<std::string>();
    const auto reason = doc.at("reason").get<std::string>();
    Check(reason == "手動" || reason == "更新前" || reason == "復元前" ||
          reason == "修復前" || reason == "アンインストール前", "バックアップの種類が不正です。");
    Snapshot snap;
    snap.data = Read(meta);
    snap.record = Decode(snap.data, Location(slot));
    const auto& files = doc.at("files");
    Check(files.is_array() && files.size() == snap.record.files.size(), "バックアップの件数が一致しません。");
    size_t i = 0;
    for (const auto& [name, expected] : snap.record.files) {
        const auto key = std::to_string(i);
        const auto& item = files.at(i++);
        if (item.is_null()) continue;
        const auto sha = item.at("sha256").get<std::string>();
        Check(item.size() == 2 && item.at("size").is_number_unsigned() && sha.size() == 64 &&
              sha.find_first_not_of("0123456789abcdef") == std::string::npos, "バックアップの情報が不正です。");
        const File file{item.at("size").get<Bytes>(), sha};
        snap.actual.emplace(name, file);
        if (staged) {
            CopyChecked(source(key), temp / key, file);
            staged->emplace(name, temp / key);
        }
    }
    if (staged) {
        Write(temp / "package.json", snap.data);
        staged->emplace(snap.record.PathName(), temp / "package.json");
        if (snap.Complete() && Starts(slot, "engine/"))
            Manifest(staged->at("nesora/" + snap.record.version + "/manifest.json"), snap.record.version);
    }
    const auto date = id.substr(0,4) + "/" + id.substr(4,2) + "/" + id.substr(6,2) + " " +
                      id.substr(9,2) + ":" + id.substr(11,2) + ":" + id.substr(13,2);
    info = {id, slot, snap.record.version, date + "　" + Name(slot) + " " + snap.record.version +
            "　" + reason + "（" + snap.Summary() + "）", snap.Complete()};
    return snap;
}

struct Plan {
    Snapshot previous;
    std::string action, details;
    std::vector<std::string> changes;
    std::set<std::string> replacements;
    bool backup = false, restart = false;
};

Json Comparable(const std::string& text)
{
    auto j = Parse(text);
    std::sort(j["files"].begin(), j["files"].end());
    if (j["requires"].contains("preview")) {
        auto& features = j["requires"]["preview"]["engine"]["features"];
        std::sort(features.begin(), features.end());
    }
    return j;
}

bool RunningManager(const Path& path)
{
    wchar_t module[32768];
    const auto size = GetModuleFileNameW(nullptr, module, 32768);
    Check(size && size < 32768, "起動中のマネージャーの場所を確認できません。");
    return fs::equivalent(module, path);
}

Path WritableRoot(const Path& root)
{
    Check(root.is_absolute() && fs::is_directory(root), "導入先のフォルダーを確認してください。");
    const auto resolved = fs::canonical(root);
    for (const auto& part : resolved) {
        const auto folder = Lower(part.u8string());
        Check(folder != "voices" && folder != ".deleted-characters" && folder != ".deleted-styles" &&
              folder != backupDir, "キャラクターやバックアップの保存場所は選べません。音諳ふるのルートを選んでください。");
    }
    return resolved;
}

class RootLock {
    HANDLE file;
public:
    explicit RootLock(const Path& root)
        : file(CreateFileW((root / ".nesora-install.lock").c_str(), GENERIC_WRITE | DELETE, 0, nullptr,
                           CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr))
    {
        Check(file != INVALID_HANDLE_VALUE, "導入先を使用できません。他の更新が終了しているか確認してください。");
    }
    ~RootLock() { CloseHandle(file); }
    RootLock(const RootLock&) = delete;
    RootLock& operator=(const RootLock&) = delete;
};

const std::string engineSettings = "settings/engines.json";

EngineDefaults ReadDefault(const Path& root)
{
    EngineDefaults result;
    try {
        const auto path = Target(root, engineSettings);
        result.selected = nesora::maker::DefaultVersion(nesora::maker::ReadSettings(path));
    } catch (const std::exception&) {
        result.warning = "設定を読み取れないため自動選択します。";
    }
    return result;
}

std::string RemovalWarning(const Path& root, const std::string& slot)
{
    if (!Starts(slot, "engine/") && !Starts(slot, "dictionary/")) return {};
    auto inventory = Inspect(root);
    const auto before = inventory;
    std::string warning;
    if (Starts(slot, "engine/")) {
        Check(ReadDefault(root).selected != slot.substr(7),
              "既定の本体です。先に別の版を既定にするか、自動選択に戻してください。");
        inventory.engines.erase(slot.substr(7));
        warning = "\nこの版を指定した音声合成ができなくなる場合があります。";
    } else {
        inventory.dictionaries.erase(slot.substr(11));
    }
    for (const auto& [maker, r] : inventory.makers)
        if (inventory.PreviewInfo(r) != before.PreviewInfo(r))
            warning += "\n" + Name(maker) + " の試聴条件を満たさなくなります。";
    return warning;
}

// Preview and commit use the same rules. Destructive operations require a
// valid installed record. Only explicit repair may replace a local edit.
Plan Prepare(const Path& root, Action action, const Snapshot& desired)
{
    Plan plan;
    const auto& next = desired.record;
    const auto& slot = next.slot;
    plan.previous = Current(root, slot);
    const auto& old = plan.previous;
    const bool managed = !old.data.empty();
    const bool same = managed && old.record.version == next.version;
    const bool uninstall = action == Action::Uninstall;
    const bool restore = action == Action::Restore;
    const bool repair = Repair(action);
    Check(managed || action == Action::Install || restore, "管理情報のあるパッケージを選んでください。");
    if (action == Action::Backup || uninstall)
        Check(old.data == desired.data, "管理情報が変更されました。再読み込みしてください。");
    if (action == Action::Backup) {
        plan.backup = true;
        plan.action = "バックアップを作成";
        plan.details = old.Summary() + "　保存 " + std::to_string(old.actual.size()) + " 件";
        return plan;
    }
    const bool self = slot == "manager" && old.actual.count(apps.at(slot)) &&
                      RunningManager(Target(root, apps.at(slot)));
    Check(!self || !uninstall, "起動中のマネージャー自身は削除できません。");
    if (repair) Check(same && desired.Complete(), "同じ版の正常な個別 ZIP またはバックアップが必要です。");
    if (same && !uninstall)
        Check(Comparable(old.data) == Comparable(desired.data), "同じ版で内容の異なるパッケージです。");
    if (managed && action == Action::Install) {
        Check(same || Version(old.record.version) < Version(next.version),
              "古い版への更新はできません。現在の版は " + old.record.version + " です。");
        Check(old.Complete(), "変更または削除されたファイルがあります。先に修復してください。");
    }

    size_t kept = 0, edits = 0;
    bool existing = false;
    std::string affected;
    std::set<std::string> names;
    for (const auto& entry : old.record.files) names.insert(entry.first);
    if (!uninstall) for (const auto& entry : next.files) names.insert(entry.first);
    for (const auto& name : names) {
        const auto path = Target(root, name);
        const bool wanted = !uninstall && desired.actual.count(name);
        const bool present = fs::exists(path);
        if (present) {
            existing = true;
            if (wanted && (old.actual.count(name) ? desired.actual.at(name) == old.actual.at(name)
                                                  : desired.actual.at(name).Matches(path))) continue;
            Check(old.actual.count(name), "未管理のファイルは上書きできません。\n" + name);
            const bool edited = !(old.actual.at(name) == old.record.files.at(name));
            if (edited && uninstall) {
                ++kept;
                if (kept <= 3) affected += "\n残すファイル　" + name;
                continue;
            }
            if (edited && !repair)
                throw std::runtime_error("手元で変更されたファイルがあります。修復してから復元してください。\n" + name);
            if (edited && ++edits <= 3) affected += "\n退避して修復　" + name;
            Check(!self || name != apps.at("manager") || action == Action::Install,
                  "マネージャー自身の修復・復元は別の場所のマネージャーから実行してください。");
            plan.replacements.insert(name);
        } else if (!wanted) continue;
        plan.changes.push_back(name);
    }

    if (uninstall) {
        plan.action = "アンインストール";
        plan.details = "変更済みのファイルは残します（" + std::to_string(kept) + " 件）。" + affected +
                       RemovalWarning(root, slot);
    } else if (repair) {
        plan.action = "修復";
        plan.details = "変更済み " + std::to_string(edits) + " 件を含め、配布時の内容に戻します。" + affected;
    } else if (restore) {
        plan.action = managed ? "復元　" + old.record.version + " → " + next.version : "復元";
        plan.details = "保存時の状態に戻します（" + desired.Summary() + "）。";
        if (!desired.Complete()) plan.details += "\n変更や欠落も再現されます。";
    } else if (managed) plan.action = "更新　" + old.record.version + " → " + next.version;
    else if (existing) plan.action = "既存ファイルを管理に登録（不足分を追加）";
    else plan.action = Starts(slot, "engine/") ? "本体を追加（旧版は保持）" : "新規導入";

    if (same && !uninstall && plan.changes.empty()) {
        plan.action = "導入済み（変更なし）";
        plan.details.clear();
        return plan;
    }
    if (!plan.details.empty()) plan.details += "\n";
    plan.details += "管理情報を除くファイルの追加・変更・削除　" + std::to_string(plan.changes.size()) + " 件";
    plan.restart = self && action == Action::Install && !same;
    plan.backup = managed;
    if (managed) {
        plan.details += "\n実行前に現在の状態を自動バックアップします。";
        plan.replacements.insert(next.PathName());
    }
    plan.changes.push_back(next.PathName());
    return plan;
}

struct Move {
    Path from, to;
    std::string previousFile;
    bool Run() const { return MoveFileW(from.c_str(), to.c_str()) != 0; }
    bool Undo() const { return MoveFileW(to.c_str(), from.c_str()) != 0; }
};
} // namespace

std::string ArchiveKey(const std::string& name)
{
    ValidatePath(name);
    return Lower(name);
}

Path ArchiveTarget(const Path& root, const std::string& relative)
{
    return Target(root, relative);
}

std::string FileSHA256(const Path& path) { return Hash(path); }

std::vector<Item> Scan(const Path& root, EngineDefaults* defaults)
{
    auto items = Inspect(root).items;
    if (defaults) {
        *defaults = ReadDefault(root);
        bool available = false;
        for (auto& item : items) {
            if (!item.engine || item.version.empty()) continue;
            if (item.compatible && defaults->automatic.empty()) defaults->automatic = item.version;
            if (item.version == defaults->selected) available = item.compatible;
            if (!item.compatible) item.details += "\nこの版は現在の制作器の既定版に設定できません。";
        }
        if (!defaults->selected.empty() && !available)
            defaults->warning = "指定した版が使用できないため自動選択します。";
    }
    return items;
}

void SetDefaultEngine(const Path& folder, const std::string& version)
{
    const auto root = WritableRoot(folder);
    RootLock lock(root);
    if (!version.empty()) {
        const auto items = Inspect(root).items;
        Check(std::any_of(items.begin(), items.end(), [&](const auto& item) {
            return item.engine && item.compatible && item.version == version;
        }), "現在の制作器に対応する本体を選択してください。");
    }
    const auto path = Target(root, engineSettings);
    const bool exists = fs::exists(path);
    if (!exists && version.empty()) return;
    if (exists) Check(fs::is_regular_file(path) && fs::file_size(path) <= 65536,
                      "設定ファイルの種類またはサイズを確認してください。");
    Json settings;
    try {
        settings = nesora::maker::ReadSettings(path);
    } catch (const std::exception&) {
        // Keep an unreadable original when the user explicitly resets it.
        const auto backup = Target(root, "settings/engines-" + NewId() + ".bak");
        Check(fs::copy_file(path, backup), "元の設定を退避できません。");
        settings = Json::object();
    }
    if (version.empty()) settings.erase("defaultVersion");
    else settings["defaultVersion"] = version;
    const auto bytes = settings.dump(2) + "\n";
    Check(bytes.size() <= 65536, "設定ファイルが大きすぎます。");
    fs::create_directory(path.parent_path());
    const auto temp = Target(root, "settings/engines-" + NewId() + ".tmp");
    Check(!fs::exists(temp), "設定の作業ファイルを作成できません。");
    try {
        std::ofstream output(temp, std::ios::binary);
        output.write(bytes.data(), bytes.size());
        output.close();
        Check(output && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH),
              "本体の既定版を保存できません。設定フォルダーの書き込み権限を確認してください。");
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        throw;
    }
}

std::vector<BackupInfo> History(const Path& root)
{
    std::vector<BackupInfo> entries;
    const auto dir = Target(root, backupDir);
    if (!fs::exists(dir)) return entries;
    for (const auto& entry : fs::directory_iterator(dir)) {
        const auto id = entry.path().filename().u8string();
        BackupInfo info;
        try {
            OpenSnapshot(root, id, info);
            entries.push_back(std::move(info));
        } catch (const std::exception&) {
            // A damaged snapshot must not hide other restore points.
            entries.push_back({id, {}, {}, "読み取り不可　" + id, false});
        }
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.id > b.id; });
    return entries;
}

struct Installation::State {
    Path root, temp, saved;
    std::string id, zipHash;
    Staged staged;
    Snapshot desired;
    Action action;
    Plan plan;
    Item preview;
    bool keep = false, used = false;

    ~State() {
        std::error_code ignored;
        if (!keep && !temp.empty()) fs::remove_all(temp, ignored);
    }
};

Installation::Installation(const Path& root, const Path& archive)
    : Installation(root, Action::Install, {}, archive) {}

Installation::Installation(const Path& root, Action action, const std::string& slot, const Path& source,
                           const std::string& expectedDigest)
    try : state(std::make_unique<State>())
{
    auto& s = *state;
    s.action = action;
    s.root = WritableRoot(root);
    s.id = NewId();
    const auto temp = s.root / (".install-" + s.id);
    Check(fs::create_directory(temp), "作業フォルダーを作成できません。");
    s.temp = temp;
    std::string notes;
    auto& dest = s.desired;
    if (action == Action::Install || action == Action::RepairZip) {
        Check(fs::is_regular_file(source) && fs::file_size(source) <= 1024 * MiB, "個別 ZIP を確認してください（上限 1 GB）。");
        const auto digest = Hash(source);
        Check(expectedDigest.empty() || digest == expectedDigest, "ダウンロードした ZIP の SHA-256 が一致しません。");
        const auto sidecar = Path(source).concat(L".sha256");
        const bool checked = fs::exists(sidecar);
        if (checked) {
            auto text = Read(sidecar, 4096);
            Check(text.substr(0, 64) == digest && (text.size() == 64 || isspace((unsigned char)text[64])),
                  "ZIP の SHA-256 が照合ファイルと一致しません。");
        }
        s.zipHash = digest;
        dest.record = Unpack(source, temp, s.staged);
        Check(Hash(source) == digest, "確認中に ZIP が変更されました。");
        dest.data = Read(s.staged.at(dest.record.PathName()));
        dest.actual = dest.record.files;
        notes = checked ? "\nZIP の SHA-256 は照合済みです。" : "\nZIP の照合ファイル（.sha256）はありません。";
        notes += "\n" + digest;
    } else if (action == Action::Restore || action == Action::RepairBackup) {
        BackupInfo info;
        dest = OpenSnapshot(s.root, source.u8string(), info, &s.staged, temp);
        notes = "\n" + info.label;
    } else {
        const auto location = Location(slot);
        dest.data = Read(Target(s.root, location));
        dest.record = Decode(dest.data, location);
    }
    const auto& r = dest.record;
    Check((action == Action::Install && slot.empty()) || slot == r.slot, "選択中のパッケージと対象が異なります。");
    s.plan = Prepare(s.root, action, dest);
    if (s.plan.restart) {
        // Online downloads are discarded before the confirmation dialog opens.
        CopyChecked(source, temp / "manager.zip", File{fs::file_size(source), s.zipHash});
        notes += "\nこのマネージャーを自動で終了し、更新後に再起動します。別に開いているマネージャーは閉じてください。";
    }
    if (s.plan.backup) Target(s.root, backupDir);
    if (!s.staged.empty() && !r.requirements.empty()) notes += Inspect(s.root).PreviewInfo(r);
    s.preview = {r.slot, Name(r.slot), r.version, s.plan.action, s.plan.details + notes, Starts(r.slot, "engine/")};
} catch (const Json::exception&) {
    throw std::runtime_error("管理 JSON、バックアップまたは本体の manifest.json に誤りがあります。");
}

Installation::~Installation() = default;
const Item& Installation::Preview() const { return state->preview; }
Path Installation::SavedBackup() const { return state->saved; }

bool Installation::RequiresRestart() const { return state->plan.restart; }

// Both processes derive this from their own independently verified previews.
// No paths or move instructions are loaded from a handoff file.
std::string Installation::PlanDigest() const
{
    const auto& s = *state;
    std::istringstream preview(Json::array({
        s.plan.previous.data, s.desired.data, s.plan.changes, s.plan.replacements
    }).dump());
    return HashStream(preview, "更新内容");
}

std::string Installation::ManagerHash() const
{
    return state->desired.actual.at(apps.at("manager")).sha;
}

void Installation::StartSelfUpdate()
{
    auto& s = *state;
    Check(RequiresRestart() && !s.used, "自己更新を開始できません。");
    RootLock lock(s.root);
    const auto& previous = s.plan.previous;
    selfupdate::Start(s.root, s.id, s.zipHash, PlanDigest(),
                      previous.actual.at(apps.at("manager")).sha);
    s.used = true;
}

void Installation::Apply()
{
    Check(!RequiresRestart(), "マネージャー自身は終了後に更新してください。");
    Commit({});
}

void Installation::Commit(const std::function<void()>& afterSwap)
{
    auto& s = *state;
    Check(!s.used, "この処理はすでに終了しています。");
    s.used = true;
    const auto& r = s.desired.record;
    RootLock lock(s.root);
    const char* changed = "確認後にファイルが変更されました。もう一度やり直してください。";
    if (!s.staged.empty()) {
        Check(Read(s.staged.at(r.PathName())) == s.desired.data, changed);
        for (const auto& [name, file] : s.desired.actual)
            Check(file.Matches(s.staged.at(name)), changed);
    }
    const auto plan = Prepare(s.root, s.action, s.desired);
    Check(plan.previous.data == s.plan.previous.data && plan.previous.actual == s.plan.previous.actual &&
          plan.changes == s.plan.changes && plan.replacements == s.plan.replacements &&
          plan.details == s.plan.details, changed);

    std::vector<Move> moves;
    std::vector<Path> directories;
    Path backup;
    if (plan.backup) {
        backup = Target(s.root, backupDir + "/" + NewId());
        SaveSnapshot(s.root, s.temp / "backup", plan.previous, s.action);
        moves.push_back({s.temp / "backup", backup});
    }
    for (const auto& name : plan.changes) {
        const auto path = Target(s.root, name);
        if (plan.replacements.count(name)) {
            const auto handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE,
                FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            Check(handle != INVALID_HANDLE_VALUE, "使用中または書き込みできないファイルです。対象アプリを閉じてください。\n" + name);
            CloseHandle(handle);
            moves.push_back({path, s.temp / ("old-" + std::to_string(moves.size())), name});
        }
        if (s.staged.count(name)) moves.push_back({s.staged.at(name), path});
    }

    size_t done = 0;
    try {
        for (const auto& move : moves) {
            if (move.to.parent_path() != s.temp) {
                Path current = s.root;
                for (const auto& part : move.to.parent_path().lexically_relative(s.root)) {
                    current /= part;
                    if (fs::create_directory(current)) directories.push_back(current);
                }
            }
            Check(move.Run(), "ファイルを差し替えられません。対象アプリを閉じてください。\n" + move.to.u8string());
            ++done;
            // A file could have changed while the backup was being copied.
            // Verify the actual bytes moved aside before allowing their removal.
            if (!move.previousFile.empty()) {
                if (move.previousFile == r.PathName()) Check(Read(move.to) == plan.previous.data, changed);
                else Check(plan.previous.actual.at(move.previousFile).Matches(move.to), changed);
            }
        }
        s.saved = backup;
        if (afterSwap) afterSwap();
    } catch (...) {
        while (done) if (!moves[--done].Undo()) s.keep = true;
        for (auto i = directories.rbegin(); i != directories.rend(); ++i) {
            std::error_code ignored;
            fs::remove(*i, ignored); // Only empty directories created by this attempt.
        }
        Check(!s.keep, "復元できなかったファイルがあります。退避先を保管してください。\n" + s.temp.u8string());
        throw;
    }
}
} // namespace packages
