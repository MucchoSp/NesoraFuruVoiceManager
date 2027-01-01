// SPDX-License-Identifier: MIT
#pragma once

#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <memory>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <thread>
#include <unistd.h>
#endif

namespace nesora {
// Key the lock by directory identity so aliases and file replacement do not
// split a transaction. The caller must re-read the document after acquiring it.
class DirectoryLock {
public:
    explicit DirectoryLock(const std::filesystem::path& directory,
                           const char* busy = "ほかの画面で同じフォルダーに保存中です。少し待ってからもう一度保存してください。")
    {
        const auto parent = std::filesystem::absolute(directory);
        constexpr auto failure = "対象フォルダーをロックできません。フォルダーの場所とアクセス権を確認してください。";
#ifdef _WIN32
        const auto folder = CreateFileW(parent.c_str(), FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (folder == INVALID_HANDLE_VALUE) throw std::runtime_error(failure);
        BY_HANDLE_FILE_INFORMATION info{};
        const auto ok = GetFileInformationByHandle(folder, &info);
        CloseHandle(folder);
        if (!ok) throw std::runtime_error(failure);
        const auto name = L"Global\\NesoraFuru.DocumentSave." + std::to_wstring(info.dwVolumeSerialNumber)
            + L"." + std::to_wstring(info.nFileIndexHigh) + L"." + std::to_wstring(info.nFileIndexLow);
        mutex_.reset(CreateMutexW(nullptr, FALSE, name.c_str()));
        if (!mutex_) throw std::runtime_error(failure);
        const auto result = WaitForSingleObject(mutex_.get(), 2000);
        // An abandoned mutex also grants ownership. Always check the disk again.
        if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED)
            throw std::runtime_error(result == WAIT_TIMEOUT ? busy : failure);
#else
        fd_ = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (fd_ < 0) throw std::runtime_error(failure);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (::flock(fd_, LOCK_EX | LOCK_NB) != 0) {
            const bool retry = errno == EWOULDBLOCK || errno == EINTR;
            if (!retry || std::chrono::steady_clock::now() >= deadline) {
                ::close(fd_);
                throw std::runtime_error(retry ? busy : failure);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
#endif
    }
    DirectoryLock(const DirectoryLock&) = delete;
    DirectoryLock& operator=(const DirectoryLock&) = delete;
    ~DirectoryLock()
    {
#ifdef _WIN32
        ReleaseMutex(mutex_.get());
#else
        ::close(fd_);
#endif
    }
private:
#ifdef _WIN32
    std::unique_ptr<void, decltype(&CloseHandle)> mutex_{nullptr, CloseHandle};
#else
    int fd_ = -1;
#endif
};
}
