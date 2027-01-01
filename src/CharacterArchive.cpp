// SPDX-License-Identifier: MIT
#include "CharacterArchive.h"
#include "DistributionPrivacy.h"
#include "Packages.h"
#include "VoiceCatalog.h"
#include <NesoraVoiceFormat.h>
#define NOMINMAX
#include <windows.h>
#include <unzip.h>
#include <zip.h>
#include <iowin32.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace characters {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
constexpr size_t MiB = 1024 * 1024, MaxTotal = 128 * MiB, MaxFiles = 1024;

void Require(bool ok, const std::string& message)
{
    if (!ok) throw std::runtime_error(message);
}

bool Image(const std::string& name)
{
    const auto ext = fs::u8path(name).extension().wstring();
    return !_wcsicmp(ext.c_str(), L".png") || !_wcsicmp(ext.c_str(), L".jpg") || !_wcsicmp(ext.c_str(), L".jpeg");
}

size_t Limit(const std::string& name)
{
    return Image(name) ? 32 * MiB : name.size() >= 5 && name.substr(name.size()-5) == ".json" ? 8 * MiB : MiB;
}

void CheckExtension(const Path& file)
{
    const auto ext = file.extension().wstring();
    Require(!_wcsicmp(ext.c_str(), L".nsvoice") || !_wcsicmp(ext.c_str(), L".zip"),
            "拡張子は .nsvoice または .zip を指定してください。");
}

std::string Field(const Json& object, const char* key, const std::string& path)
{
    const auto it = object.find(key);
    Require(it != object.end() && it->is_string(), path + " の " + key + " を確認してください。");
    const auto value = it->get<std::string>();
    Require(value.find_first_not_of(" \t\r\n") != std::string::npos &&
            value.find_first_of("\r\n\0", 0, 3) == std::string::npos, path + " の " + key + " が不正です。");
    return value;
}

Json Parse(const std::string& data, const std::string& name, int format)
{
    std::vector<std::set<std::string>> keys;
    auto result = Json::parse(data, [&](int depth, Json::parse_event_t event, Json& value) {
        Require(depth <= 64, name + " の階層が深すぎます。");
        if (event == Json::parse_event_t::object_start) keys.emplace_back();
        if (event == Json::parse_event_t::object_end) keys.pop_back();
        if (event == Json::parse_event_t::key)
            Require(keys.back().insert(value.get<std::string>()).second, name + " に重複したキーがあります。");
        return true;
    }, false);
    Require(result.is_object() && result.contains("formatVersion") &&
            result["formatVersion"].is_number_integer() && result["formatVersion"] == format,
            name + " が壊れているか、形式が未対応です。形式 " + std::to_string(format) + " で保存してください。");
    return result;
}

struct Reader {
    unzFile handle;
    ~Reader() { if (handle) unzClose(handle); }
};
struct Writer {
    zipFile handle;
    ~Writer() { if (handle) zipClose(handle, nullptr); }
};
} // namespace

void Archive::Add(const std::string& path, std::string data)
{
    Require(files.size() < MaxFiles && data.size() <= Limit(path) && data.size() <= MaxTotal - bytes,
            "配布できるファイル数またはサイズを超えています。\n" + path);
    bytes += data.size();
    Require(files.emplace(path, std::move(data)).second, "同じファイルが複数あります。\n" + path);
}

void Archive::CheckIds(const Path& root, const Path& except) const
{
    packages::ArchiveTarget(root, "voices");
    if (!fs::exists(root / "voices")) return;
    for (const auto& item : ReadVoiceCatalog(root).characters) {
        if (item.folder == except) continue;
        Require(!ids.count(item.id), "同じキャラクター ID が登録済みです。\n" + item.name);
        for (const auto& voice : item.voices)
            Require(!ids.count(voice.id), "同じ声 ID が登録済みです。\n" + item.name + " / " + voice.Label());
    }
}

Archive Archive::Collect(const Path& source)
{
    Archive archive;
    archive.folder = source.filename().u8string();
    const auto root = source.parent_path().parent_path();
    packages::ArchiveTarget(root, "voices/" + archive.folder);
    archive.Validate(source);
    archive.CheckIds(root, source);
    return archive;
}

// Pull only known files and explicitly referenced content from disk. On import,
// require that the archive contains exactly that same set.
void Archive::Validate(const Path& source)
{
    const bool exporting = !source.empty();
    if (exporting && privacy::CheckText(folder, "キャラクターフォルダー名"))
        contacts.insert("キャラクターフォルダー名");
    std::set<std::string> selected, keys, stylesOnDisk;
    auto include = [&](const std::string& name, bool optional = false) {
        if (selected.count(name)) return true;
        const auto key = packages::ArchiveKey(folder + "/" + name);
        if (exporting) {
            if (privacy::CheckText(name, "収録ファイル名")) contacts.insert(name);
            const auto file = packages::ArchiveTarget(source, name);
            if (optional && !fs::exists(file)) return false;
            Require(fs::is_regular_file(file), "必要なファイルがありません。\n" + name);
            const auto size = fs::file_size(file);
            Require(size <= Limit(name) && size <= MaxTotal - bytes, "ファイルが大きすぎます。\n" + name);
            std::string data(static_cast<size_t>(size), '\0');
            std::ifstream input(file, std::ios::binary);
            Require(bool(input.read(data.data(), data.size())) && input.peek() == EOF, "読み取れません。\n" + name);
            if (Image(name) && privacy::CleanImage(data, name)) cleanedImages.push_back(name);
            Add(name, std::move(data));
        } else if (!files.count(name)) {
            Require(optional, "必要なファイルがありません。\n" + name);
            return false;
        }
        Require(keys.insert(key).second, "ファイル名が重複しています。\n" + name);
        selected.insert(name);
        return true;
    };
    auto document = [&](const std::string& name, bool optional) {
        if (selected.count(name) || !include(name, optional)) return;
        const auto& data = files.at(name);
        const auto begin = data.compare(0, 3, "\xef\xbb\xbf") == 0 ? 3 : 0;
        Require(data.find_first_not_of(" \t\r\n", begin) != std::string::npos && data.find('\0') == std::string::npos &&
                MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data.data(), int(data.size()), nullptr, 0),
                "文書が空か UTF-8 で読み取れません。\n" + name);
        if (exporting && privacy::CheckText(data, name)) contacts.insert(name);
        documents.push_back(name);
    };
    auto metadata = [&](const Json& obj, const std::string& path, const std::string& prefix) {
        if (exporting) {
            if (privacy::CheckJson(obj, path)) contacts.insert(path);
            review.push_back(path);
            auto show = [&](const Json& record, const char* key, const char* label) {
                const auto it = record.find(key);
                if (it != record.end() && it->is_string() && !it->get_ref<const std::string&>().empty())
                    review.push_back(std::string("  ") + label + "　" + it->get<std::string>());
            };
            show(obj, "author", "作者");
            show(obj, "copyright", "著作権");
            show(obj, "description", "説明");
            show(obj, "profile", "プロフィール");
            if (obj.contains("sampleText")) {
                show(obj.at("sampleText"), "text", "試聴文");
                show(obj.at("sampleText"), "aques", "試聴文（AquesTalk 記法）");
            }
        }
        Require(ids.insert(Field(obj, "ID", path)).second, "ID が重複しています。\n" + path);
        nesora::license::CheckTypes(obj);
        const auto info = nesora::license::Read(obj);
        nesora::license::Validate(info);
        if (!info.file.empty()) document(prefix + info.file, false);
        document(prefix + "TERMS-OF-USE.txt", true);
        for (const auto* stem : {"README", "LICENSE", "COPYING"})
            for (const auto* ext : {"", ".txt", ".md"}) document(prefix + stem + ext, true);
        if (!info.name.empty() || !info.version.empty() || !info.file.empty() || !info.url.empty()) {
            auto note = path + "　" + info.name;
            if (!info.version.empty()) note += "　" + info.version;
            if (!info.file.empty()) note += "\n  " + prefix + info.file;
            if (!info.url.empty()) note += "\n  " + info.url;
            warnings.push_back(note);
        }
    };
    include("profile.json");
    const auto profile = Parse(files.at("profile.json"), "profile.json", 1);
    name = Field(profile, "name", "profile.json");
    version = Field(profile, "version", "profile.json");
    if (profile.contains("author") && profile.at("author").is_string()) author = profile.at("author").get<std::string>();
    const auto defaultId = Field(profile, "defaultVoiceId", "profile.json");
    metadata(profile, "profile.json", "");
    const auto common = nesora::license::Read(profile);
    if (common.file.empty() && common.url.empty() && !selected.count("TERMS-OF-USE.txt"))
        warnings.push_back("共通規約のファイル・URL が未指定です。配布元の案内や同梱文書を確認してください。");
    for (const auto* stem : {"README", "LICENSE", "COPYING"})
        for (const auto* ext : {"", ".txt", ".md"}) document(std::string("resources/") + stem + ext, true);
    if (profile.contains("resources")) {
        const auto& assets = profile.at("resources");
        Require(assets.is_object(), "resources が不正です。");
        for (const auto& [key, asset] : assets.items()) {
            Require((key == "icon" || key == "character") && asset.is_string(), "画像の指定を確認してください。");
            const auto file = asset.get<std::string>();
            if (file.empty()) continue;
            Require(file.rfind("resources/", 0) == 0 && Image(file), "画像は resources 内の PNG・JPEG を指定してください。");
            include(file);
            const auto& image = files.at(file);
            Require(image.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0 || image.compare(0, 3, "\xff\xd8\xff") == 0,
                    "画像の形式を確認してください。\n" + file);
        }
    }
    if (exporting) {
        const auto voices = packages::ArchiveTarget(source, "voices");
        Require(fs::is_directory(voices) && !fs::exists(source / "voice.json"),
                "配布する話し方は voices 内の話し方ごとのフォルダーに保存してください。");
        for (const auto& entry : fs::directory_iterator(voices)) {
            if (!entry.is_directory()) continue;
            const auto style = entry.path().filename().u8string();
            if ((style.front() == '.' || style == "backups" || style == "backup") &&
                !fs::exists(packages::ArchiveTarget(voices, style + "/voice.json"))) continue;
            stylesOnDisk.insert(style);
        }
    } else {
        for (const auto& [path, data] : files)
            if (path.rfind("voices/", 0) == 0 && path.find('/', 7) != std::string::npos)
                stylesOnDisk.insert(path.substr(7, path.find('/', 7) - 7));
    }
    bool foundDefault = false;
    for (const auto& style : stylesOnDisk) {
        const auto prefix = "voices/" + style + "/";
        const auto voiceFile = prefix + "voice.json", ruleFile = prefix + "prosody.json";
        include(voiceFile);
        include(ruleFile);
        const auto voice = Parse(files.at(voiceFile), voiceFile, 2);
        const auto rules = Parse(files.at(ruleFile), ruleFile, 1);
        if (exporting && privacy::CheckJson(rules, ruleFile)) contacts.insert(ruleFile);
        Require(rules.contains("type") && rules.at("type") == "rule", "韻律の type を確認してください。\n" + ruleFile);
        Require(voice.contains("formants") && voice.at("formants").is_object() &&
                voice.contains("consonants") && voice.at("consonants").is_object() &&
                voice.contains("fricative") && voice.at("fricative").is_number() &&
                voice.contains("f0") && voice.at("f0").is_number() && voice.at("f0") > 0,
                "声の合成用データを確認してください。\n" + voiceFile);
        Field(voice, "name", voiceFile);
        Field(voice, "version", voiceFile);
        metadata(voice, voiceFile, prefix);
        const bool preferred = voice.at("ID") == defaultId;
        foundDefault |= preferred;
        styles.push_back(Field(voice, "styleName", voiceFile) + (preferred ? "（既定）" : ""));
    }
    Require(foundDefault, "既定の話し方が見つかりません。キャラクターの編集で設定してください。");
    for (const auto& [path, data] : files)
        Require(selected.count(path), "配布対象外のファイルが含まれています。\n" + path);
}

Archive Archive::Open(const Path& file)
{
    CheckExtension(file);
    Require(fs::is_regular_file(file) && fs::file_size(file) <= MaxTotal + 4 * MiB, "配布ファイルのサイズを確認してください。");
    zlib_filefunc64_def callbacks{};
    fill_win32_filefunc64W(&callbacks);
    Reader reader{unzOpen2_64(file.c_str(), &callbacks)};
    auto zip = reader.handle;
    unz_global_info64 info{};
    Require(zip && unzGetGlobalInfo64(zip, &info) == UNZ_OK && info.number_entry &&
            info.number_entry <= MaxFiles * 2 && unzGoToFirstFile(zip) == UNZ_OK, "キャラクターの ZIP を読み取れません。");
    Archive result;
    std::set<std::string> seen;
    for (size_t i = 0; i < info.number_entry; ++i) {
        unz_file_info64 entry{};
        char raw[769]{};
        Require((!i || unzGoToNextFile(zip) == UNZ_OK) &&
                unzGetCurrentFileInfo64(zip, &entry, raw, sizeof(raw), nullptr, 0, nullptr, 0) == UNZ_OK &&
                entry.size_filename && entry.size_filename < sizeof(raw), "ZIP のファイル名を確認できません。");
        std::string path(raw, entry.size_filename);
        const bool dir = path.back() == '/';
        if (dir) path.pop_back();
        auto key = packages::ArchiveKey(path);
        const auto type = (entry.external_fa >> 16) & 0170000;
        Require((!type || type == (dir ? 0040000 : 0100000)) && !(entry.external_fa & FILE_ATTRIBUTE_REPARSE_POINT)
                && !(entry.flag & 1) && seen.insert(key).second, "リンク・暗号化・重複した項目は使用できません。\n" + path);
        const auto slash = path.find('/');
        if (i == 0) result.folder = path.substr(0, slash);
        Require(result.folder == path.substr(0, slash) && (dir || slash != std::string::npos),
                "ZIP 直下にキャラクターのフォルダーを1つだけ入れてください。");
        if (dir) {
            Require(!entry.uncompressed_size, "フォルダーの情報が不正です。");
            continue;
        }
        const auto name = path.substr(slash + 1);
        Require(entry.uncompressed_size <= Limit(name) && entry.uncompressed_size <= MaxTotal - result.bytes &&
                unzOpenCurrentFile(zip) == UNZ_OK, "展開上限を超えているか、読み取れません。\n" + name);
        std::string data(static_cast<size_t>(entry.uncompressed_size), '\0');
        size_t offset = 0;
        while (offset < data.size()) {
            const int n = unzReadCurrentFile(zip, data.data() + offset, static_cast<unsigned>(data.size() - offset));
            Require(n > 0, "ZIP が破損しています。\n" + name);
            offset += n;
        }
        char extra{};
        Require(unzReadCurrentFile(zip, &extra, 1) == 0 && unzCloseCurrentFile(zip) == UNZ_OK,
                "ZIP のサイズまたは CRC が一致しません。\n" + name);
        result.Add(name, std::move(data));
    }
    result.Validate();
    return result;
}

void Archive::Write(const Path& file, bool replace) const
{
    CheckExtension(file);
    const auto temp = file.parent_path() / (".nsvoice-" + nesora::NewVoiceId() + ".zip");
    Require(!fs::exists(temp), "作業ファイルが既にあります。");
    try {
        zlib_filefunc64_def callbacks{};
        fill_win32_filefunc64W(&callbacks);
        Writer writer{zipOpen2_64(temp.c_str(), APPEND_STATUS_CREATE, nullptr, &callbacks)};
        Require(writer.handle, "配布ファイルを作成できません。");
        for (const auto& [name, data] : files) {
            const auto path = folder + "/" + name;
            zip_fileinfo stamp{};
            stamp.tmz_date.tm_year = 1980;
            stamp.tmz_date.tm_mday = 1;
            Require(zipOpenNewFileInZip4_64(writer.handle, path.c_str(), &stamp, nullptr, 0, nullptr, 0,
                    nullptr, Z_DEFLATED, Z_DEFAULT_COMPRESSION, 0, -MAX_WBITS, DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY,
                    nullptr, 0, 0, 1u << 11, 0) == ZIP_OK &&
                    zipWriteInFileInZip(writer.handle, data.data(), static_cast<unsigned>(data.size())) == ZIP_OK &&
                    zipCloseFileInZip(writer.handle) == ZIP_OK, "ZIP に書き込めません。\n" + name);
        }
        const int rc = zipClose(writer.handle, nullptr);
        writer.handle = nullptr;
        Require(rc == ZIP_OK && Open(temp).files == files, "作成した ZIP の内容を検証できません。");
        Require(MoveFileExW(temp.c_str(), file.c_str(), replace ? MOVEFILE_REPLACE_EXISTING : 0),
                "配布ファイルを保存できません。保存先と同名ファイルを確認してください。");
    } catch (...) {
        std::error_code ec;
        fs::remove(temp, ec);
        throw;
    }
}

Path Archive::Install(const Path& root) const
{
    CheckIds(root);
    const auto voices = packages::ArchiveTarget(root, "voices");
    const auto destination = packages::ArchiveTarget(root, "voices/" + folder);
    Require(!fs::exists(destination), "同名のフォルダーが既にあります。上書きせずに中止しました。\n" + folder);
    const auto stage = root / (".nsvoice-" + nesora::NewVoiceId());
    Require(fs::create_directory(stage), "作業フォルダーを作成できません。");
    try {
        for (const auto& [name, data] : files) {
            const auto path = packages::ArchiveTarget(stage, name);
            fs::create_directories(path.parent_path());
            Require(!fs::exists(path), "展開先の名前が重複しています。\n" + name);
            std::ofstream out(path, std::ios::binary);
            out.write(data.data(), data.size());
            out.close();
            Require(bool(out), "書き込みに失敗しました。\n" + name);
        }
        fs::create_directories(voices);
        Require(MoveFileW(stage.c_str(), destination.c_str()), "追加できません。保存先と同名フォルダーを確認してください。");
    } catch (...) {
        std::error_code ec;
        fs::remove_all(stage, ec);
        throw;
    }
    return destination;
}
} // namespace characters
