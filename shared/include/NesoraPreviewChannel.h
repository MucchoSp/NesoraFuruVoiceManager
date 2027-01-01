// SPDX-License-Identifier: MIT
#pragma once
#include <wx/process.h>
#include <wx/log.h>
#ifdef _WIN32
#include "NesoraVoiceFormat.h"
#include <wx/stdpaths.h>
#include <wx/timer.h>
#include <windows.h>
#include <cstring>
#include <memory>

namespace nesora::preview {
struct Reply {
    std::string report, wave;
};

// One pagefile-backed section per request. Only the opaque random name is
// passed on the command line. The kernel reclaims it even if either side dies.
class Channel {
    static constexpr DWORD capacity = 16 * 1024 * 1024;
    struct Header { DWORD state, text, audio; };
    enum : DWORD { Request = 0x4e530501, Success, Error };
    std::unique_ptr<void, decltype(&CloseHandle)> section{nullptr, CloseHandle};
    std::unique_ptr<void, decltype(&UnmapViewOfFile)> view{nullptr, UnmapViewOfFile};

    void Open(const std::string& token, bool create)
    {
        if (token.size() != 32 || token.find_first_not_of("0123456789abcdef") != std::string::npos)
            throw std::runtime_error("試聴用の識別子が無効です。");
        const auto name = L"Local\\NesoraFuru.Preview.1." + std::wstring(token.begin(), token.end());
        if (create) {
            HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, capacity, name.c_str());
            const auto error = GetLastError();
            section.reset(h);
            if (error == ERROR_ALREADY_EXISTS) throw std::runtime_error("試聴用の識別子が重複しました。");
        } else {
            section.reset(OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name.c_str()));
        }
        if (section) view.reset(MapViewOfFile(section.get(), FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, capacity));
        if (!view) throw std::runtime_error("試聴用の共有メモリを開けません。");
    }

    void Put(DWORD state, const std::string& text, const std::string& audio = {})
    {
        if (text.size() > capacity - sizeof(Header) || audio.size() > capacity - sizeof(Header) - text.size())
            throw std::runtime_error("試聴用データが大きすぎます。");
        auto* data = static_cast<char*>(view.get()) + sizeof(Header);
        std::memcpy(data, text.data(), text.size());
        std::memcpy(data + text.size(), audio.data(), audio.size());
        const Header h{state, static_cast<DWORD>(text.size()), static_cast<DWORD>(audio.size())};
        std::memcpy(view.get(), &h, sizeof(h));
    }

    Reply Take(DWORD state)
    {
        Header h{};
        std::memcpy(&h, view.get(), sizeof(h));
        if (h.state != state || !h.text || h.text > capacity - sizeof(h) ||
            h.audio > capacity - sizeof(h) - h.text || (state != Success && h.audio))
            throw std::runtime_error("試聴用データを取得できません。");
        const auto* data = static_cast<const char*>(view.get()) + sizeof(h);
        Reply value{{data, h.text}, {data + h.text, h.audio}};
        SecureZeroMemory(view.get(), sizeof(h) + h.text + h.audio);
        return value;
    }

public:
    std::wstring Prepare(const std::string& request)
    {
        const auto token = NewVoiceId();
        Open(token, true);
        Put(Request, request);
        return std::wstring(token.begin(), token.end());
    }

    Reply Receive(int status)
    {
        if (status == 0 || status == 2) {
            try { return Take(status == 0 ? Success : Error); }
            catch (const std::exception&) {}
        }
        return {};
    }

    template<class Render>
    static int Run(const wxString& token, Render render)
    {
        wxLogNull quiet;
        try {
            Channel channel;
            channel.Open(token.utf8_string(), false);
            auto request = channel.Take(Request);
            try {
                std::string wave;
                auto report = render(request.report, wave);
                channel.Put(Success, report, wave);
                return 0;
            } catch (const std::exception& e) {
                channel.Put(Error, e.what());
                return 2;
            }
        } catch (const std::exception&) { return 1; }
    }
};

// Each request gets its own non-inheritable job. Binding it at creation avoids
// leaving an unowned child if the GUI exits inside CreateProcessW.
class Process : private wxTimer {
    using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
    Handle job{nullptr, CloseHandle}, child{nullptr, CloseHandle};
    Channel channel;
    virtual void OnTerminate(int pid, int status) = 0;

    void Notify() override
    {
        const auto state = WaitForSingleObject(child.get(), 0);
        if (state == WAIT_TIMEOUT) return;
        Stop();
        DWORD code = 1;
        if (state != WAIT_OBJECT_0 || !GetExitCodeProcess(child.get(), &code)) code = 1;
        // The GUI thread handles both cancellation and completion. The callback
        // takes ownership and destroys this object, including the stopped timer.
        OnTerminate(static_cast<int>(GetProcessId(child.get())), static_cast<int>(code));
    }

public:
    ~Process() override
    {
        Stop();
        job.reset(); // Last handle: terminate only this request, even on GUI teardown.
        if (child) WaitForSingleObject(child.get(), 50);
    }

    void Launch(const std::string& request)
    {
        const auto token = channel.Prepare(request);
        const auto exe = wxStandardPaths::Get().GetExecutablePath().ToStdWstring();
        auto command = L"\"" + exe + L"\" --preview-memory " + token;
        job.reset(CreateJobObjectW(nullptr, nullptr));
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job || !SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation,
                                             &limits, sizeof(limits)))
            throw std::runtime_error("試聴用プロセスの終了管理を設定できません。");

        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        auto storage = std::make_unique<unsigned char[]>(size);
        auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.get());
        if (!size || !InitializeProcThreadAttributeList(list, 1, 0, &size))
            throw std::runtime_error("試聴用プロセスの起動準備に失敗しました。");
        std::unique_ptr<_PROC_THREAD_ATTRIBUTE_LIST, decltype(&DeleteProcThreadAttributeList)>
            attributes(list, DeleteProcThreadAttributeList);
        HANDLE owner = job.get();
        if (!UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                                       &owner, sizeof(owner), nullptr, nullptr))
            throw std::runtime_error("試聴用プロセスの終了管理を設定できません。");

        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.lpAttributeList = list;
        PROCESS_INFORMATION info{};
        if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                            EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW, nullptr, nullptr,
                            &startup.StartupInfo, &info))
            throw std::runtime_error("試聴用プロセスを起動できません。");
        child.reset(info.hProcess);
        CloseHandle(info.hThread);
        if (!Start(16)) throw std::runtime_error("試聴用プロセスの終了を確認できません。");
    }

    Reply Receive(int status) { return channel.Receive(status); }
};

inline void Cancel(Process* process) { delete process; }
} // namespace nesora::preview
#else
namespace nesora::preview {
using Process = wxProcess;
inline void Cancel(Process* process)
{
    // wxExecute still owns the completion notification on these platforms.
    wxLogNull quiet;
    wxProcess::Kill(process->GetPid(), wxSIGKILL);
}
}
#endif
