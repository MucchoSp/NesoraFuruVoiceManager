// SPDX-License-Identifier: MIT
#define NOMINMAX
#include <windows.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

// Only this test translation unit substitutes the three I/O operations.
// Exercise the actual temporary file on disk without filling up the drive.
namespace nesora::dialogs::document {
enum class Fault { None, ShortWrite, Flush, Close };
static Fault fault;
static bool injected;

static BOOL WriteFile(HANDLE file, const void* data, DWORD count, DWORD* written, OVERLAPPED* overlap)
{
    if (fault == Fault::ShortWrite) {
        injected = true;
        count /= 2;
    }
    return ::WriteFile(file, data, count, written, overlap);
}

static BOOL FlushFileBuffers(HANDLE file)
{
    if (fault == Fault::Flush) {
        injected = true;
        return FALSE;
    }
    return ::FlushFileBuffers(file);
}

static BOOL CloseHandle(HANDLE file)
{
    const auto closed = ::CloseHandle(file);
    if (fault == Fault::Close) {
        injected = true;
        return FALSE;
    }
    return closed;
}
}

#include <NesoraDocumentFile.h>

namespace fs = std::filesystem;
using namespace nesora::dialogs;

static void Check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

static void Exercise(const fs::path& folder)
{
    const auto path = folder / L"音諳 テスト.json";
    const auto collision = folder / (".nesora-save-" + std::to_string(GetCurrentProcessId()) + "-0.tmp");
    std::ofstream(collision) << "unrelated";
    const std::string initial = "original", edited = "new contents";
    for (bool existing : {false, true}) {
        const Snapshot expected = existing ? Snapshot(initial) : std::nullopt;
        using document::Fault;
        for (auto failure : {Fault::ShortWrite, Fault::Flush, Fault::Close}) {
            document::fault = failure;
            document::injected = false;
            bool failed = false;
            try { WriteIfUnchanged(path, edited, expected); }
            catch (const std::runtime_error&) { failed = true; }
            Check(document::injected && failed && ReadSnapshot(path) == expected, "failure changed original");
            for (const auto& item : fs::directory_iterator(folder))
                Check(item.path() == collision || item.path() == path, "temporary file left behind");
        }
        document::fault = Fault::None;
        Check(WriteIfUnchanged(path, existing ? edited : initial, expected), "retry failed");
    }
    Check(!WriteIfUnchanged(path, initial, std::nullopt), "unexpected creation overwritten");
    Check(!WriteIfUnchanged(path, initial, initial), "stale copy overwritten");
    Check(ReadSnapshot(path) == edited && ReadSnapshot(collision) == "unrelated", "unexpected changes");
    fs::remove(path);
    fs::remove(collision);
    Check(fs::is_empty(folder), "conflict cleanup failed");
}

int main()
try {
    const auto folder = fs::temp_directory_path() / ("NesoraDoc-" + std::to_string(GetCurrentProcessId()) +
        "-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Check(fs::create_directory(folder), "cannot create private test directory");
    try { Exercise(folder); }
    catch (...) {
        fs::remove_all(folder);
        throw;
    }
    fs::remove(folder);
    std::cout << "PASS short write, flush, close, retry, conflict and exclusive creation\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
