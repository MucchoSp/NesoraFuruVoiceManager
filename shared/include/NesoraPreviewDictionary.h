// SPDX-License-Identifier: MIT
#pragma once
#include <filesystem>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif

namespace nesora::preview {
// Only for a single-request worker, after loading the engine by absolute path.
// ABI 1's MeCab uses CreateFileA for dictionary files. Let Windows resolve the
// directory in Unicode and give MeCab an ASCII path, even on non-UTF-8 systems.
template<class Load>
void WithDictionary(const std::filesystem::path& dictionary, Load load)
{
#ifdef _WIN32
    namespace fs = std::filesystem;
    // Never introduce a user-selected dictionary into the DLL search path.
    if (!dictionary.is_absolute() || !SetDllDirectoryW(L""))
        throw std::runtime_error("辞書の読み込みを準備できません。");
    std::error_code ec;
    const auto previous = fs::current_path(ec);
    if (!ec) fs::current_path(dictionary, ec);
    if (ec) throw std::runtime_error("Open JTalk の辞書フォルダーを開けません。");
    try {
        load(".");
    } catch (...) {
        fs::current_path(previous, ec);
        throw;
    }
    fs::current_path(previous, ec);
    if (ec) throw std::runtime_error("辞書の読み込み後に作業フォルダーを復元できません。");
#else
    load(dictionary.c_str());
#endif
}
} // namespace nesora::preview
