// SPDX-License-Identifier: MIT
#pragma once
#ifdef _WIN32
#include "NesoraVoiceFormat.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <thread>

namespace nesora::preview {
// ABI 1 reads rules from an ifstream. Serve that single read inside the worker.
// A nonblocking pipe lets us join the writer even if the DLL never opens the path.
template<class Load>
void WithRules(const std::string& rules, Load load)
{
    const std::string name = R"(\\.\pipe\NesoraFuru.Rules.)" + NewVoiceId();
    HANDLE raw = CreateNamedPipeA(name.c_str(), PIPE_ACCESS_OUTBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                  PIPE_TYPE_BYTE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS,
                                  1, 65536, 0, 0, nullptr);
    if (raw == INVALID_HANDLE_VALUE) throw std::runtime_error("試聴用の韻律を準備できません。");
    std::unique_ptr<void, decltype(&CloseHandle)> pipe(raw, CloseHandle);
    std::atomic<bool> stop{false};
    bool sent = false;
    std::thread writer([&, server = std::move(pipe)]() mutable {
        while (!stop && !ConnectNamedPipe(server.get(), nullptr)) {
            const auto e = GetLastError();
            if (e == ERROR_PIPE_CONNECTED) break;
            if (e != ERROR_PIPE_LISTENING) return;
            Sleep(1);
        }
        ULONG pid = 0;
        if (stop || !GetNamedPipeClientProcessId(server.get(), &pid) || pid != GetCurrentProcessId()) return;
        size_t offset = 0;
        while (offset < rules.size() && !stop) {
            DWORD n = 0;
            const auto size = static_cast<DWORD>((std::min)(size_t(65536), rules.size() - offset));
            if (!WriteFile(server.get(), rules.data() + offset, size, &n, nullptr)) return;
            offset += n;
            if (!n) Sleep(1);
        }
        sent = offset == rules.size();
        server.reset(); // EOF for the JSON parser.
    });
    try {
        load(name);
    } catch (...) {
        stop = true;
        writer.join();
        throw;
    }
    stop = true;
    writer.join();
    if (!sent) throw std::runtime_error("試聴用の韻律を転送できません。");
}
} // namespace nesora::preview
#endif
