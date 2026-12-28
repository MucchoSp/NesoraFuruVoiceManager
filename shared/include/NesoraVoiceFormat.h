// SPDX-License-Identifier: MIT
#pragma once
#include <stdexcept>
#include <utility>
#include <random>
#include <string>

namespace nesora {
inline constexpr int VoiceFormatVersion = 2;

inline std::string NewVoiceId()
{
    std::random_device random;
    std::uniform_int_distribution<unsigned> nibble(0, 15);
    constexpr char hex[] = "0123456789abcdef";
    std::string id(32, '0');
    for (auto& digit : id) digit = hex[nibble(random)];
    id[12] = '4';
    id[16] = hex[8 | (nibble(random) & 3)];
    return id;
}

template<class Json>
void NormalizeProsody(Json& data)
{
    if (!data.is_object()) throw std::invalid_argument("韻律にはオブジェクトが必要です。");
    for (auto key : {"version", "formatVersion"})
        if (data.contains(key) && (!data.at(key).is_number_integer() || data.at(key) != 1))
            throw std::invalid_argument("未対応の韻律形式です。formatVersion は整数の 1 を指定してください。");
    data.erase("version");
    data["formatVersion"] = 1;
    if (!data.contains("type")) data["type"] = "rule";
}


// Used when creating or editing application documents. Preserve extensions.
// A missing formatVersion denotes the pre-versioned layout, never a future file.
template<class Json>
bool NormalizeVoice(Json& data)
{
    if (!data.is_object())
        throw std::invalid_argument("voice.json の最上位にはオブジェクトが必要です。");
    const bool legacy = !data.contains("formatVersion");
    if (!legacy) {
        const auto& version = data.at("formatVersion");
        if (!version.is_number_integer() || (version != 1 && version != VoiceFormatVersion))
            throw std::invalid_argument("未対応の声ファイル形式です。formatVersion は整数の 1 と 2 に対応しています。");
    }

    bool changed = legacy || data.at("formatVersion") != VoiceFormatVersion;
    auto rename = [&](Json& item, const char* oldKey, const char* key) {
        if (!item.contains(oldKey)) return;
        if (!item.contains(key)) {
            auto value = item.at(oldKey);
            item[key] = std::move(value);
        }
        item.erase(oldKey);
        changed = true;
    };
    rename(data, "parent", "author");
    rename(data, "parentVoice", "parentVoiceName");
    rename(data, "parentNesora", "parentCharacterName");
    rename(data, "parent_Nesora", "parentCharacterName");
    if (data.contains("consonants"))
        for (auto& sound : data.at("consonants")) {
            rename(sound, "vowelVetors", "vowelVectors");
            rename(sound, "frequencys", "frequencies");
        }
    if (data.contains("fricativeResponse"))
        rename(data.at("fricativeResponse"), "lowpass", "lowPass");
    if (data.contains("formants"))
        for (auto& bank : data.at("formants"))
            if (bank.is_array())
                for (auto& point : bank) rename(point, "intencity", "intensity");
    if (data.contains("harmonics")) {
        auto& h = data.at("harmonics");
        rename(h, "intensitys", "intensities");
        rename(h, "intencitys", "intensities");
        rename(h, "evenIntencity", "evenIntensity");
        rename(h, "oddIntencity", "oddIntensity");
    }
    if (data.contains("phonation")) {
        auto& p = data.at("phonation");
        rename(p, "simmer", "shimmer");
        rename(p, "creakProsobability", "creakProbability");
        rename(p, "creakIntencity", "creakIntensity");
    }
    if (changed) data["formatVersion"] = VoiceFormatVersion;
    return changed;
}
} // namespace nesora
