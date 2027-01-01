#include "Packages.h"
#include "Diagnostics.h"
#include "Updates.h"
#include <NesoraEngineSelection.h>
#include <iostream>

int wmain(int argc, wchar_t** argv)
{
    try {
        if (argc >= 2 && std::wstring(argv[1]).find(L"--nesora-") == 0) {
            std::vector<std::wstring> args(argv + 1, argv + argc);
            if (args.front() == L"--nesora-update") packages::Installation::FinishSelfUpdate(args);
            else {
                if (args.front() == L"--nesora-updated" && std::filesystem::exists("fail-startup")) return 1;
                auto status = packages::Installation::RestartStatus(args);
                if (status.empty()) return 2;
                std::ofstream("restarted.txt") << status;
            }
            return 0;
        }
        if ((argc == 3 || argc == 4) && std::wstring(argv[2]) == L"environment") {
            std::cout << (argc == 3 ? diagnostics::EnvironmentInfo(argv[1]) :
                          diagnostics::EnvironmentInfo(argv[1], argv[3])) << "\n";
            return 0;
        }
        if (argc == 5 && std::wstring(argv[2]) == L"diagnose") {
            auto out = nlohmann::json::object();
            for (const auto& row : diagnostics::Inspect(argv[1], argv[3], argv[4]))
                out[row.name] = {{"warning", row.state == diagnostics::State::Warning},
                                 {"summary", row.summary}, {"details", row.details}};
            std::cout << out.dump() << "\n";
            return 0;
        }
        if (argc >= 3 && std::wstring(argv[2]) == L"updates") {
            using namespace packages::updates;
            Progress progress;
            Fetch fetch = GitHubReleases;
            if (argc >= 4) fetch = [&](const std::string& repo, unsigned page, const Progress&) {
                std::ifstream file(packages::Path(argv[3]) / (repo + "-" + std::to_string(page) + ".json"));
                if (!file) throw std::runtime_error("offline");
                return std::string(std::istreambuf_iterator<char>(file), {});
            };
            auto out = nlohmann::json::object();
            for (const auto& row : Check(argv[1], progress, fetch)) {
                if (argc >= 6 && packages::Path(argv[4]).u8string() == (row.local.engine ? "engine" : row.local.slot)) {
                    const std::wstring mode = argv[5];
                    auto transfer = [&](const std::string& repo, std::uint64_t id, const Progress&, const Sink& sink) {
                        std::ifstream file(packages::Path(argv[3]) / repo / std::to_string(id), std::ios::binary);
                        if (!file) throw std::runtime_error("asset not found");
                        char buffer[8192];
                        while (file) {
                            file.read(buffer, sizeof(buffer));
                            if (file.gcount()) sink(buffer, static_cast<size_t>(file.gcount()));
                            if (mode == L"cancel" && id == row.zip.id) progress.cancel = true;
                        }
                    };
                    auto package = Download(argv[1], row, progress, argc == 7 ? argv[6] : L"", transfer);
                    if (package) {
                        std::cout << package->Preview().status << std::endl;
                        if (mode == L"apply") package->Apply();
                    }
                    return 0;
                }
                out[row.local.engine ? "engine" : row.local.slot] = {
                    {"download", row.Downloadable()}, {"install", row.Installable()},
                    {"status", row.Label()}, {"local", row.local.version}, {"version", row.version},
                    {"archive", row.archive}, {"page", row.page}, {"details", row.details}
                };
            }
            if (argc >= 6) return 2;
            std::cout << out.dump() << "\n";
            return 0;
        }
        if (argc == 2) {
            for (const auto& item : packages::Scan(argv[1]))
                std::cout << item.slot << "\t" << item.version << "\t" << item.status << "\t" << item.details << "\n";
            return 0;
        }
        if (argc == 3 && std::wstring(argv[2]) == L"history") {
            for (const auto& b : packages::History(argv[1]))
                std::cout << b.id << "\t" << b.slot << "\t" << b.label << "\n";
            return 0;
        }
        if (argc >= 3 && std::wstring(argv[2]) == L"default") {
            if (argc == 4) packages::SetDefaultEngine(argv[1], packages::Path(argv[3]).u8string());
            packages::EngineDefaults settings;
            packages::Scan(argv[1], &settings);
            std::cout << settings.selected << "\t" << settings.automatic << "\t" << settings.warning << "\n";
            return 0;
        }
        if (argc == 5 && std::wstring(argv[2]) == L"order") {
            nlohmann::json voice;
            voice["engine"]["recommendedVersion"] = packages::Path(argv[3]).u8string();
            voice["engine"]["minimumVersion"] = packages::Path(argv[4]).u8string();
            for (const auto& pair : nesora::maker::Candidates(argv[1], "NesoraFuruLib.dll", voice))
                std::cout << pair.second.filename().u8string() << "\n";
            return 0;
        }
        if (argc != 4 && argc != 6) return 2;
        using packages::Action;
        const std::wstring op = argv[2];
        const auto action = argc == 4 ? Action::Install :
            op == L"backup" ? Action::Backup : op == L"restore" ? Action::Restore :
            op == L"repair" ? Action::RepairZip : op == L"repair-backup" ? Action::RepairBackup :
            op == L"remove" ? Action::Uninstall : throw std::runtime_error("unknown command");
        packages::Installation package(argv[1], action,
            argc == 4 ? "" : packages::Path(argv[3]).u8string(), argc == 4 ? argv[2] : argv[4]);
        const auto& item = package.Preview();
        std::cout << item.slot << "\t" << item.status << "\t" << item.details << std::endl;
        const std::wstring mode = argv[argc-1];
        if (mode == L"wait") std::cin.get();
        if (mode == L"self") {
            if (!package.RequiresRestart()) return 2;
            std::cout << "confirm" << std::endl;
            std::cin.get();
            package.StartSelfUpdate();
            std::cout << "ready" << std::endl;
            std::cin.get(); // Simulate a manager still shutting down.
        } else if (mode != L"cancel") package.Apply();
        if (!package.SavedBackup().empty())
            std::cout << "saved=" << package.SavedBackup().filename().u8string() << "\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
