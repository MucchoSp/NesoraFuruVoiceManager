#include "VoiceCatalog.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

static void Expect(bool test, const char* message)
{
    if (!test) throw std::runtime_error(message);
}

static void Write(const fs::path& file, const std::string& contents)
{
    fs::create_directories(file.parent_path());
    std::ofstream stream(file);
    stream << contents;
    Expect(stream.good(), "fixture write");
}

int main()
{
    const auto root = fs::temp_directory_path() /
        ("NesoraCatalog-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 1;
    int status = 0;
    try {
        const auto character = root / "voices" / fs::u8path("キャラクター A");
        const auto styles = character / "voices";
        Write(character / "profile.json", R"({"name":"A","description":"profile"})");
        Write(styles / "default/voice.json", R"({"name":"same name","version":"v1"})");
        const auto soft = styles / fs::u8path("01 小声");
        Write(soft / "voice.json", R"({"name":"same name","description":"soft"})");
        Write(styles / "bad/voice.json", "{");
        Write(character / "resources/voice.json", "{}");
        Write(root / "voices/old/voice.json", R"({"name":"B"})");
        Write(root / "voices/C/profile.json", "null");
        Write(root / "voices/C/voices/default/voice.json", "{}");
        auto catalog = ReadVoiceCatalog(root);
        Expect(catalog.characters.size() == 3 && catalog.unreadable == 1, "invalid voice isolation");
        auto& first = catalog.characters.at(0);
        Expect(first.name == "A" && first.description == "profile", "character metadata");
        Expect(first.voices.size() == 2 && first.voices.at(0).style == "default", "default first");
        Expect(first.voices.at(0).version == "v1" && first.voices.at(1).description == "soft", "voice metadata");
        Expect(first.voices.at(1).folder == soft, "same voice names must keep different paths");
        Expect(catalog.characters.at(1).voices.front().folder == root / "voices/old", "legacy path");
        Expect(catalog.characters.at(2).name == "C", "profile fallback");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        status = 1;
    }
    fs::remove_all(root);
    return status;
}
