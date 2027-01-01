// SPDX-License-Identifier: MIT
#pragma once
#include <cstring>
#include <filesystem>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <windows.h>

namespace nesora::makerui::wave_export {
namespace fs = std::filesystem;

struct File {
    HANDLE handle;
    explicit File(HANDLE value) : handle(value) {}
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    ~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};

// Include file identity to notice a replacement even if size and timestamps match.
using Revision = std::tuple<DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD>;
inline std::optional<Revision> Inspect(const fs::path& path)
{
    if (!path.is_absolute() || path.relative_path().native().find(L':') != std::wstring::npos)
        throw std::runtime_error("通常のファイルを指定してください。");
    File file(CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                          FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                          OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (file.handle == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND) return std::nullopt;
        throw std::runtime_error("保存先を確認できません。");
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileType(file.handle) != FILE_TYPE_DISK || !GetFileInformationByHandle(file.handle, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        throw std::runtime_error("通常のファイルを指定してください。");
    if (info.dwFileAttributes & FILE_ATTRIBUTE_READONLY)
        throw std::runtime_error("読み取り専用のファイルには上書きできません。");
    return Revision{info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow,
                    info.ftLastWriteTime.dwHighDateTime, info.ftLastWriteTime.dwLowDateTime,
                    info.nFileSizeHigh, info.nFileSizeLow};
}

// Only ever write to a file we created exclusively. Until the flush succeeds,
// closing the handle (including on process termination) discards incomplete data.
class Output : private File {
public:
    explicit Output(const fs::path& path)
        : File(CreateFileW(path.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL, nullptr))
    {
        if (handle == INVALID_HANDLE_VALUE)
            throw std::runtime_error("ファイルを新規作成できません。保存先を確認してください。");
        FILE_DISPOSITION_INFO discard{TRUE};
        if (!SetFileInformationByHandle(handle, FileDispositionInfo, &discard, sizeof(discard)))
            throw std::runtime_error("この保存先では書き込み中のファイルを保護できません。");
    }

    void Write(std::string_view bytes)
    {
        DWORD written = 0;
        if (bytes.empty() || bytes.size() > MAXDWORD ||
            !WriteFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) ||
            written != bytes.size() || !FlushFileBuffers(handle))
            throw std::runtime_error("WAV ファイルを書き込めません。");
    }

    void Keep()
    {
        FILE_DISPOSITION_INFO keep{FALSE};
        if (!SetFileInformationByHandle(handle, FileDispositionInfo, &keep, sizeof(keep)))
            throw std::runtime_error("WAV ファイルを確定できません。");
    }

    void Replace(const fs::path& path, const Revision& previous)
    {
        // Rename the same open file. Never fall back to copying into a locked destination.
        const auto length = static_cast<DWORD>(path.native().size() * sizeof(wchar_t));
        const auto size = sizeof(FILE_RENAME_INFO) + length;
        auto buffer = std::make_unique<unsigned char[]>(size);
        auto* rename = new (buffer.get()) FILE_RENAME_INFO{};
        rename->ReplaceIfExists = TRUE;
        rename->FileNameLength = length;
        std::memcpy(rename->FileName, path.c_str(), length);
        if (Inspect(path) != previous)
            throw std::runtime_error("確認中に保存先が変更されたため、書き出しを中止しました。");
        Keep();
        if (!SetFileInformationByHandle(handle, FileRenameInfo, rename, static_cast<DWORD>(size))) {
            FILE_DISPOSITION_INFO discard{TRUE};
            if (!SetFileInformationByHandle(handle, FileDispositionInfo, &discard, sizeof(discard)))
                throw std::runtime_error("WAV を置き換えられず、保存先に一時ファイルが残りました。");
            throw std::runtime_error("WAV を置き換えられません。別のファイル名で書き出してください。");
        }
    }
};

inline void Save(const fs::path& path, std::string_view bytes, const std::optional<Revision>& previous)
{
    if (_wcsicmp(path.extension().c_str(), L".wav") != 0)
        throw std::runtime_error("WAV ファイルを指定してください。");
    // CREATE_NEW also protects against a file appearing after the initial check.
    auto output = path;
    if (previous) {
        if (Inspect(path) != previous)
            throw std::runtime_error("確認中に保存先が変更されたため、書き出しを中止しました。");
        output += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    }
    Output file(output);
    file.Write(bytes);
    if (previous) file.Replace(path, *previous);
    else file.Keep();
}
}
