// SPDX-License-Identifier: MIT
#pragma once

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace nesora::dialogs {
// A missing file is distinct from an empty file. Compare the original bytes, not normalized JSON.
using Snapshot = std::optional<std::string>;

inline Snapshot ReadSnapshot(const std::filesystem::path& path)
{
    if (!std::filesystem::exists(path)) return std::nullopt;
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("ファイルを開けません。\n" + path.u8string());
    std::string data{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (file.bad()) throw std::runtime_error("ファイルを読み込めません。\n" + path.u8string());
    return data;
}

namespace document {
namespace fs = std::filesystem;

inline void Discard(const fs::path& temp)
{
    std::error_code ec;
    fs::remove(temp, ec);
    if (ec) throw std::runtime_error("一時ファイルを削除できません。保存先を確認してください。\n" + temp.u8string());
}

// The caller owns the temporary name only after exclusive creation succeeds.
// No wx logging here: the editor reports the failure once, after cleanup.
inline bool Stage(const fs::path& temp, std::string_view bytes)
{
    constexpr auto createError = "一時ファイルを作成できません。保存先の権限と空き容量を確認してください。";
    constexpr auto writeError = "一時ファイルへの書き込みを完了できません。保存先の空き容量と権限を確認してください。";
#ifdef _WIN32
    const auto file = CreateFileW(temp.c_str(), GENERIC_WRITE | DELETE, 0, nullptr,
                                  CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_EXISTS) return false;
        throw std::runtime_error(createError);
    }
    // Discard incomplete bytes even if the process exits during writing.
    FILE_DISPOSITION_INFO disposition{TRUE};
    const bool protectedFile = SetFileInformationByHandle(file, FileDispositionInfo, &disposition, sizeof(disposition)) != 0;
    DWORD written = 0;
    bool ok = protectedFile && bytes.size() <= MAXDWORD &&
              WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
              written == bytes.size() && FlushFileBuffers(file);
    if (ok) {
        disposition.DeleteFile = FALSE;
        ok = SetFileInformationByHandle(file, FileDispositionInfo, &disposition, sizeof(disposition)) != 0;
    }
    const bool discard = protectedFile && !ok;
    const bool closed = CloseHandle(file) != 0;
#else
    const int file = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (file < 0) {
        if (errno == EEXIST) return false;
        throw std::runtime_error(createError);
    }
    const bool discard = false;
    const auto written = ::write(file, bytes.data(), bytes.size());
    const bool ok = written >= 0 && static_cast<size_t>(written) == bytes.size() && ::fsync(file) == 0;
    const bool closed = ::close(file) == 0;
#endif
    if (!ok || !closed) {
        if (!discard) Discard(temp);
        throw std::runtime_error(writeError);
    }
    return true;
}

// Same-directory rename only. In particular, do not enable MOVEFILE_COPY_ALLOWED.
inline bool Publish(const fs::path& temp, const fs::path& target, bool replace)
{
#ifdef _WIN32
    if (MoveFileExW(temp.c_str(), target.c_str(), replace ? MOVEFILE_REPLACE_EXISTING : 0)) return true;
    const auto error = GetLastError();
    if (!replace && (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS)) return false;
    if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION)
        throw std::runtime_error("保存先のファイルが使用中です。使用中のアプリを閉じてからもう一度保存してください。");
#else
    if (!replace) {
        if (::link(temp.c_str(), target.c_str()) == 0) {
            Discard(temp);
            return true;
        }
        if (errno == EEXIST) return false;
    } else {
        std::error_code ec;
        const auto perms = fs::status(target, ec).permissions();
        if (!ec) fs::permissions(temp, perms & fs::perms::all, ec);
        if (!ec && ::rename(temp.c_str(), target.c_str()) == 0) return true;
    }
#endif
    throw std::runtime_error("保存先のファイルを更新できません。読み取り専用の設定や書き込み権限を確認してください。");
}
} // namespace document

inline bool WriteIfUnchanged(const std::filesystem::path& path, const std::string& bytes, const Snapshot& expected)
{
    const auto target = std::filesystem::absolute(path);
#ifdef _WIN32
    const auto pid = GetCurrentProcessId();
#else
    const auto pid = ::getpid();
#endif
    const auto prefix = ".nesora-save-" + std::to_string(pid) + "-";
    for (int i = 0; i < 16; ++i) {
        const auto temp = target.parent_path() / (prefix + std::to_string(i) + ".tmp");
        if (!document::Stage(temp, bytes)) continue;
        try {
            if (ReadSnapshot(target) == expected && document::Publish(temp, target, expected.has_value()))
                return true;
        } catch (...) {
            document::Discard(temp);
            throw;
        }
        document::Discard(temp);
        return false;
    }
    throw std::runtime_error("一時ファイルを作成できません。別の保存先を選んでください。");
}
}
