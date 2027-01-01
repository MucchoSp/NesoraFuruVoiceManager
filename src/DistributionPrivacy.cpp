// SPDX-License-Identifier: MIT
#include "DistributionPrivacy.h"
#include <stdexcept>
#include <string_view>

namespace characters::privacy {
namespace {
bool Letter(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

std::string Fold(std::string text)
{
    for (auto& ch : text)
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    return text;
}

bool LocalPath(const std::string& text)
{
    if (text.find("\\\\") != std::string::npos) return true;
    for (size_t i = 0; i + 2 < text.size(); ++i) {
        if (Letter(text[i]) && text[i+1] == ':' && (text[i+2] == '\\' || text[i+2] == '/') &&
            (!i || !Letter(text[i-1]))) return true;
    }
    const auto lower = Fold(text);
    for (const auto token : {"file:/", "%userprofile%", "%localappdata%", "%appdata%", "%temp%", "%tmp%"})
        if (lower.find(token) != std::string::npos) return true;
    for (const auto token : {"/users/", "/home/", "/mnt/", "//"}) {
        for (auto i = lower.find(token); i != std::string::npos; i = lower.find(token, i+1)) {
            if (!i || std::string_view(" \n\r\t\"'(").find(lower[i-1]) != std::string_view::npos)
                return true;
        }
    }
    return false;
}

// Strip descriptive metadata without decoding or recompressing pixel data.
// Match shared/tools/nesora_privacy.py and its common test vectors.
std::string Filter(const std::string& data, const std::string& file)
{
    const auto invalid = [&]() {
        throw std::runtime_error("配布用画像の構造を確認できません。PNG または JPEG で保存し直してください。\n" + file);
    };
    const auto n = data.size();
    const auto byte = [&](size_t i) { return static_cast<unsigned char>(data[i]); };
    if (data.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0) {
        std::string out = data.substr(0, 8);
        bool pixels = false;
        for (size_t i = 8; i + 12 <= n;) {
            size_t size = 0;
            for (size_t j = 0; j < 4; ++j) size = size * 256 + byte(i + j);
            if (size > n - i - 12) invalid();
            const std::string_view tag(data.data() + i + 4, 4);
            if (i == 8 && (tag != "IHDR" || size != 13)) invalid();
            if (tag == "IDAT") pixels = true;
            if (tag != "tEXt" && tag != "iTXt" && tag != "zTXt" && tag != "eXIf" && tag != "tIME")
                out.append(data, i, size + 12);
            i += size + 12;
            if (tag == "IEND") {
                if (!pixels || size) invalid();
                return out;
            }
        }
        invalid();
    }
    if (data.compare(0, 2, "\xff\xd8") != 0) invalid();
    std::string out = data.substr(0, 2);
    bool scanning = false, pixels = false;
    for (size_t i = 2; i < n;) {
        if (scanning) {
            const auto end = data.find('\xff', i);
            if (end == std::string::npos) invalid();
            out.append(data, i, end - i);
            i = end;
        }
        const auto start = i;
        if (byte(i) != 255) invalid();
        while (i < n && byte(i) == 255) ++i;
        if (i == n) invalid();
        const auto tag = byte(i++);
        if (tag == 0xd9 && pixels) return out + "\xff\xd9";
        if (scanning && (!tag || (tag >= 0xd0 && tag <= 0xd7))) {
            out.append(data, start, i-start);
            continue;
        }
        if (!tag || (tag >= 0xd0 && tag <= 0xd9) || i + 2 > n) invalid();
        const size_t size = 256 * byte(i) + byte(i+1);
        if (size < 2 || size > n - i) invalid();
        const std::string_view payload(data.data() + i + 2, size - 2);
        // Keep colour information and thumbnail-free JFIF only. Drop COM, EXIF, XMP, IPTC.
        if ((tag != 0xfe && (tag < 0xe0 || tag > 0xef)) ||
            (tag == 0xe0 && payload.size() == 14 && payload.substr(0, 5) == std::string_view("JFIF\0",5)) ||
            (tag == 0xe2 && payload.substr(0,12) == std::string_view("ICC_PROFILE\0",12)) ||
            (tag == 0xee && payload.size() == 12 && payload.substr(0,5) == "Adobe"))
            out.append(data, start, i + size - start);
        scanning = tag == 0xda;
        pixels |= scanning;
        i += size;
    }
    invalid();
    return {};
}
} // namespace

bool CheckText(const std::string& text, const std::string& file)
{
    if (text.find('\0') != std::string::npos)
        throw std::runtime_error("表示できない文字があります。\n" + file);
    if (LocalPath(text))
        throw std::runtime_error("端末内のパスと思われる記述があります。配布する内容を確認してください。\n" + file);
    const auto lower = Fold(text);
    for (const auto token : {"password=", "api_key=", "token=", "-----begin private key-----"})
        if (lower.find(token) != std::string::npos)
            throw std::runtime_error("認証情報と思われる記述があります。配布する内容を確認してください。\n" + file);
    if (text.find('@') != std::string::npos) return true;
    // Flag phone-like digit groups for human review without copying the number.
    for (size_t i = 0; i + 11 <= text.size(); ++i) {
        if (text[i] != '0') continue;
        size_t digits = 0, separators = 0;
        for (size_t j = i; j < text.size() && j < i + 15; ++j) {
            if (text[j] >= '0' && text[j] <= '9') ++digits;
            else if (text[j] == '-') ++separators;
            else break;
            if (digits >= 10 && separators == 2) return true;
        }
    }
    return false;
}

bool CheckJson(const nlohmann::json& value, const std::string& file)
{
    if (value.is_string()) return CheckText(value.get_ref<const std::string&>(), file);
    bool contact = false;
    if (value.is_object() || value.is_array()) {
        for (const auto& item : value.items()) {
            if (value.is_object()) {
                contact |= CheckText(item.key(), file);
                const auto key = Fold(item.key());
                for (const auto reserved : {"password", "token", "access_token", "apikey", "api_key",
                                            "privatenote", "privatememo", "private_note", "private_memo"})
                    if (key == reserved && !item.value().empty() && item.value() != "")
                        throw std::runtime_error("非公開のメモまたは認証情報の項目があります。配布元を確認してください。\n" + file);
            }
            contact |= CheckJson(item.value(), file);
        }
    }
    return contact;
}

bool CleanImage(std::string& data, const std::string& file)
{
    auto cleaned = Filter(data, file);
    if (data == cleaned) return false;
    data.swap(cleaned);
    return true;
}
} // namespace characters::privacy
