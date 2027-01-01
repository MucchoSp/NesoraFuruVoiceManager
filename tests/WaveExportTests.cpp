// SPDX-License-Identifier: MIT
#include <NesoraWaveExport.h>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace nesora::makerui::wave_export;

static void Check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

template<class F> static void MustFail(F action)
{
    try { action(); }
    catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Unexpected success");
}

static std::string Read(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    Check(in.good(), "Missing output");
    return {std::istreambuf_iterator<char>(in), {}};
}

int main() try
{
    const auto folder = fs::current_path() / ("wave-test-" + std::to_string(GetCurrentProcessId()));
    Check(fs::create_directory(folder), "Test directory already exists");
    const auto path = folder / L"試聴 音声.WAV";
    const auto other = folder / L"別の音声.wav";
    using namespace std::string_literals;
    const auto original = "RIFF\0\0\0\0WAVE\0\1"s;
    const auto replacement = "RIFF\0\0\0\0WAVE\2\3"s;
    Check(!Inspect(path), "Unexpected destination");
    MustFail([&] { Inspect(folder); });
    MustFail([&] { Inspect(path.wstring() + L":stream.wav"); });
    MustFail([&] { Save(folder / "voice.json", original, std::nullopt); });
    MustFail([&] { Save(path, {}, std::nullopt); });
    {
        Output incomplete(path);
        incomplete.Write(original);
        // Unwind without committing, as on a failed write.
    }
    Check(!fs::exists(path), "Uncommitted WAV left behind");
    Save(path, original, Inspect(path));
    Check(Read(path) == original, "WAV data changed");
    Check(SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_READONLY), "Cannot mark read-only");
    MustFail([&] { Inspect(path); });
    Check(SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL), "Cannot reset attributes");
    MustFail([&] { Save(path, replacement, std::nullopt); });
    const auto confirmed = Inspect(path);
    {
        File lock(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        Check(lock.handle != INVALID_HANDLE_VALUE, "Lock failed");
        MustFail([&] { Save(path, replacement, confirmed); });
    }
    Check(Read(path) == original && Inspect(path) == confirmed, "Locked file modified");
    Save(path, replacement, confirmed);
    Check(Read(path) == replacement, "Overwrite failed");
    const auto before = Inspect(path);
    Save(other, original, Inspect(other));
    fs::last_write_time(other, fs::last_write_time(path));
    {
        Output pending(folder / L"書き込み中.tmp");
        pending.Write(replacement);
        fs::rename(other, path);
        MustFail([&] { pending.Replace(path, *before); });
    }
    MustFail([&] { Save(path, replacement, before); });
    Check(Read(path) == original, "Replaced file overwritten");
    const auto removed = Inspect(path);
    fs::remove(path);
    MustFail([&] { Save(path, replacement, removed); });
    Check(fs::is_empty(folder), "Stray files after export");
    fs::remove(folder);
    std::cout << "PASS new, interrupted, conflict, lock, replace and cleanup\n";
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
