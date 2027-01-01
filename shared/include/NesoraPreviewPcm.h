// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace nesora::preview {
// ABI 1 mono PCM. Match the engine's writeWavFile without opening a WAV file.
inline std::string Pcm(const double* samples, size_t count, uint32_t rate)
{
    if (!samples || !rate || !count || count > 30ULL * rate || count > (16 * 1024 * 1024 - 44) / 2)
        throw std::runtime_error("試聴の波形を作成できません。");
    std::string wav(44 + 2 * count, '\0');
    wav.replace(0, 4, "RIFF");
    wav.replace(8, 8, "WAVEfmt ");
    wav.replace(36, 4, "data");
    auto put = [&](size_t pos, uint32_t n) {
        for (int i = 0; i < 4; ++i) wav[pos+i] = static_cast<char>(n >> (8*i));
    };
    put(4, static_cast<uint32_t>(wav.size() - 8));
    put(16, 16);
    wav[20] = 1; // PCM
    wav[22] = 1; // mono
    put(24, rate);
    put(28, rate * 2);
    wav[32] = 2; // bytes per frame
    wav[34] = 16;
    put(40, static_cast<uint32_t>(2 * count));
    for (size_t i = 0; i < count; ++i) {
        if (!std::isfinite(samples[i])) throw std::runtime_error("有効な波形を生成できませんでした。");
        const auto pcm = static_cast<int16_t>(std::clamp(samples[i], -1.0, 1.0) * 32767.0);
        wav[44 + i*2] = static_cast<char>(pcm);
        wav[45 + i*2] = static_cast<char>(static_cast<uint16_t>(pcm) >> 8);
    }
    return wav;
}
} // namespace nesora::preview
