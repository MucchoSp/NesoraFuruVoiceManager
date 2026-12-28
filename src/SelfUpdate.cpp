#include "SelfUpdate.h"
#define NOMINMAX
#include <windows.h>
#include <stdexcept>

namespace packages {
namespace {
namespace fs = std::filesystem;
using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
constexpr DWORD waitMs = 30000;
constexpr auto manager = L"NesoraVoiceManager.exe";
constexpr auto invalid = "自己更新の引き継ぎを確認できません。";

void Require(bool ok, const char* reason = invalid)
{
    if (!ok) throw std::runtime_error(reason);
}

Path Image(HANDLE process)
{
    wchar_t path[32768];
    DWORD length = 32768;
    Require(QueryFullProcessImageNameW(process, 0, path, &length) != 0);
    return fs::canonical(path);
}

struct Session {
    Path root;
    std::wstring id;
    Session(const Path& folder, const std::wstring& token) : root(folder), id(token)
    {
        Require(id.size() == 28 && id.find_first_not_of(L"0123456789abcdef-") == std::wstring::npos);
    }

    Path Helper() const { return root / (L".nesora-update-" + id + L".exe"); }
    Path Zip() const { return root / (L".install-" + id) / "manager.zip"; }

    Handle Event(const wchar_t* step, bool create) const
    {
        auto name = L"Local\\NesoraVoiceManager-" + id + step;
        Handle event(create ? CreateEventW(nullptr, TRUE, FALSE, name.c_str())
                            : OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, name.c_str()), CloseHandle);
        Require(event && (!create || GetLastError() != ERROR_ALREADY_EXISTS));
        return event;
    }

    Handle Launch(const Path& path, const std::wstring& args, const std::string& expected) const
    {
        // Keep the checked image locked until CreateProcess has mapped it.
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        Require(file != INVALID_HANDLE_VALUE, "実行ファイルを開けません。");
        Handle lock(file, CloseHandle);
        Require(FileSHA256(path) == expected, "実行ファイルが変更されました。");
        // Reject a corrupt or wrong-platform payload without invoking the Windows loader.
        DWORD type = 0;
        Require(GetBinaryTypeW(path.c_str(), &type) && type == SCS_64BIT_BINARY,
                "Windows x64 用の実行ファイルではありません。");
        auto command = L"\"" + path.wstring() + L"\" " + args + L" " + id + L" " + std::to_wstring(GetCurrentProcessId());
        STARTUPINFOW startup{sizeof(STARTUPINFOW)}, current{};
        GetStartupInfoW(&current);
        if ((current.dwFlags & STARTF_USESHOWWINDOW) && current.wShowWindow == SW_HIDE) {
            startup.dwFlags = STARTF_USESHOWWINDOW;
            startup.wShowWindow = SW_HIDE;
        }
        PROCESS_INFORMATION process{};
        Require(CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                               root.c_str(), &startup, &process) != 0, "マネージャーを起動できません。");
        CloseHandle(process.hThread);
        return Handle(process.hProcess, CloseHandle);
    }

    void Restart(bool success, const std::string& expected) const
    {
        auto started = Event(L"-started", true);
        auto process = Launch(root / manager, success ? L"--nesora-updated" : L"--nesora-reverted", expected);
        HANDLE wait[] = {started.get(), process.get()};
        // A startup crash before the main frame exists is a failed transaction.
        // Never undo files beneath a live process, even on a slow startup.
        const auto result = WaitForMultipleObjects(2, wait, FALSE, waitMs);
        Require(result != WAIT_OBJECT_0 + 1, "再起動したマネージャーが起動直後に終了しました。");
    }
};

Handle Sender(const std::wstring& pid, const Path& expected)
{
    Require(!pid.empty() && pid.size() <= 10 && pid.find_first_not_of(L"0123456789") == std::wstring::npos);
    Handle process(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, std::stoul(pid)), CloseHandle);
    Require(process && fs::equivalent(Image(process.get()), expected));
    return process;
}
}

void selfupdate::Start(const Path& root, const std::string& id, const std::string& zipHash,
                       const std::string& planHash, const std::string& managerHash)
{
    const Session session(root, std::wstring(id.begin(), id.end()));
    auto ready = session.Event(L"-ready", true);
    auto go = session.Event(L"-go", true);
    const auto helper = session.Helper();
    Require(fs::copy_file(root / manager, helper), "更新用の一時ファイルを作成できません。");
    try {
        const auto args = L"--nesora-update " + std::wstring(zipHash.begin(), zipHash.end()) +
                          L" " + std::wstring(planHash.begin(), planHash.end());
        auto process = session.Launch(helper, args, managerHash);
        HANDLE wait[] = {ready.get(), process.get()};
        Require(WaitForMultipleObjects(2, wait, FALSE, waitMs) == WAIT_OBJECT_0 && SetEvent(go.get()),
                "更新の準備ができませんでした。ファイルの変更や空き容量を確認し、もう一度お試しください。");
    } catch (...) {
        DeleteFileW(helper.c_str());
        throw;
    }
}

// The helper is a temporary copy of the current executable. It never receives
// a destination path, a download URL, or a list of files to overwrite.
void Installation::FinishSelfUpdate(const std::vector<std::wstring>& args)
{
    const auto image = Image(GetCurrentProcess());
    std::unique_ptr<Installation> operation;
    std::string oldHash, newHash;
    Handle parent(nullptr, CloseHandle);
    if (args.size() != 5 || args[0] != L"--nesora-update") return;
    const Session session(image.parent_path(), args[3]);
    try {
        for (int i : {1, 2})
            Require(args[i].size() == 64 && args[i].find_first_not_of(L"0123456789abcdef") == std::wstring::npos);
        Require(image == session.Helper());
        parent = Sender(args[4], session.root / manager);
        auto ready = session.Event(L"-ready", false);
        auto go = session.Event(L"-go", false);
        oldHash = FileSHA256(image);
        Require(oldHash == FileSHA256(session.root / manager));
        operation = std::make_unique<Installation>(session.root, Action::Install, "manager", session.Zip(),
                                                   Path(args[1]).u8string());
        Require(operation->PlanDigest() == Path(args[2]).u8string());
        newHash = operation->ManagerHash();
        Require(SetEvent(ready.get()) != 0);
        HANDLE wait[] = {go.get(), parent.get()};
        Require(WaitForMultipleObjects(2, wait, FALSE, waitMs) == WAIT_OBJECT_0);
    } catch (const std::exception&) {
        return; // Parent stays open and reports preparation errors.
    }
    Require(WaitForSingleObject(parent.get(), waitMs) == WAIT_OBJECT_0,
            "マネージャーの終了を確認できなかったため、更新を中止しました。");
    try {
        operation->Commit([&] { session.Restart(true, newHash); });
    } catch (const std::exception& error) {
        // Commit rolls back before we try the original, hash-pinned image.
        try {
            session.Restart(false, oldHash);
        } catch (...) {
            throw std::runtime_error(std::string("更新と再起動に失敗しました。導入先とバックアップを確認してください。\n") + error.what());
        }
    }
}

std::string Installation::RestartStatus(const std::vector<std::wstring>& args)
{
    if (args.size() != 3 || (args[0] != L"--nesora-updated" && args[0] != L"--nesora-reverted")) return {};
    try {
        const auto image = Image(GetCurrentProcess());
        const Session session(image.parent_path(), args[1]);
        Require(fs::equivalent(image, session.root / manager));
        auto helper = Sender(args[2], session.Helper());
        auto started = session.Event(L"-started", false);
        Require(SetEvent(started.get()) != 0);
        if (WaitForSingleObject(helper.get(), waitMs) == WAIT_OBJECT_0)
            DeleteFileW(session.Helper().c_str());
        return args[0] == L"--nesora-updated"
            ? "マネージャーを更新しました。更新前の状態はバックアップに保存しました。"
            : "更新に失敗しました。元の版を起動しました。ほかのアプリやファイルの変更を確認してください。";
    } catch (const std::exception&) {
        return {};
    }
}
} // namespace packages
