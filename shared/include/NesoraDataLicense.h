// SPDX-License-Identifier: MIT
#pragma once
#include <regex>
#include <stdexcept>
#include <string>

namespace nesora::license {
// A pointer to the author's terms, never a set of inferred permissions.
struct Info {
    std::string name, version, file, url;
};

// Catalog scans tolerate incomplete third-party data. Editing checks the shape
// separately so that a non-object or unknown fields are never silently replaced.
template<class Json>
Info Read(const Json& document)
{
    const auto it = document.find("license");
    if (it == document.end() || !it->is_object()) return {};
    auto get = [&](const char* key) {
        const auto field = it->find(key);
        return field != it->end() && field->is_string() ? field->template get<std::string>() : std::string{};
    };
    return {get("name"), get("version"), get("file"), get("url")};
}

template<class Json>
void CheckTypes(const Json& document)
{
    const auto it = document.find("license");
    if (it == document.end()) return;
    if (!it->is_object())
        throw std::invalid_argument("利用規約情報（license）には JSON オブジェクトを指定してください。");
    for (auto key : {"name", "version", "file", "url"}) {
        const auto field = it->find(key);
        if (field != it->end() && !field->is_string())
            throw std::invalid_argument(std::string("license.") + key + " は文字列で指定してください。");
    }
}

// File names are local to the JSON that declares them. No directories, alternate
// streams, device names or executable extensions. Existence is checked at packaging.
inline void Validate(const Info& info)
{
    for (const auto* value : {&info.name, &info.version, &info.file, &info.url})
        if (value->find_first_of("\r\n\0", 0, 3) != std::string::npos)
            throw std::invalid_argument("利用規約情報は各項目を1行で指定してください。");
    if (!info.file.empty()) {
        static const std::regex textFile(R"rx((README|LICENSE|COPYING|[^\\/:*?"<>|\x00-\x1f]+\.(txt|md)))rx", std::regex::icase);
        static const std::regex device(R"(^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9]) *\.)", std::regex::icase);
        if (!std::regex_match(info.file, textFile) || std::regex_search(info.file, device))
            throw std::invalid_argument("規約ファイルは同じフォルダーのファイル名（例：TERMS-OF-USE.txt）を指定してください。");
    }
    if (!info.url.empty()) {
        static const std::regex web(R"rx(https?://[^/\\?#@\s:"<>]+(:[0-9]{1,5})?([/?#][^\s\\"<>]*)?)rx", std::regex::icase);
        if (!std::regex_match(info.url, web))
            throw std::invalid_argument("規約の URL は https:// または http:// から始まるアドレスを指定してください。");
    }
}

template<class Json>
void Set(Json& document, const std::string& key, const std::string& value)
{
    if (value.find_first_not_of(" \t\r\n") == std::string::npos) {
        auto it = document.find("license");
        if (it == document.end()) return;
        it->erase(key);
        if (it->empty()) document.erase(it);
    } else {
        document["license"][key] = value;
    }
}
} // namespace nesora::license
