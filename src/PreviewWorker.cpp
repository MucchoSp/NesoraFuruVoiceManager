// SPDX-License-Identifier: MIT
#include "ManagerPreview.h"
#include "InstallationLocation.h"
#include <NesoraEngineLoader.h>
#include <wx/filename.h>
#include <fstream>

namespace fs = std::filesystem;

// Opaque handles from ABI 1. Building the manager requires neither a linked
// engine nor a checkout of its sources.
struct NesoraHandle;
struct NesoraProsodyHandle;

namespace {
template<typename Signature>
Signature* Symbol(wxDynamicLibrary& library, const char* name)
{
    auto* address = library.GetSymbol(wxString::FromAscii(name));
    if (!address) throw std::runtime_error("試聴に対応した音諳本体が必要です。 " + std::string(name));
    return reinterpret_cast<Signature*>(address);
}

std::string Synthesize(const nlohmann::json& request, const fs::path& output)
{
    const auto text = request.at("text").get<std::string>();
    if (text.empty() || text.find('\0') != std::string::npos)
        throw std::runtime_error("読み上げる音がありません。");
    if (text.size() > 1023) throw std::runtime_error("試聴文は UTF-8 で 1023 バイト以内にしてください。");
    const auto style = fs::u8path(request.at("folder").get<std::string>());
    const bool aques = request.at("aques").get<bool>();
    // Selecting an external character folder must never redirect DLL loading.
    const auto root = fs::u8path(GetInstallationRoot().utf8_string());
    const auto dictionary = root / "dictionaries/open_jtalk_dic_utf_8-1.11";
    if (!fs::is_regular_file(dictionary / "sys.dic"))
        throw std::runtime_error("Open JTalk の辞書が見つかりません。「アプリケーション」タブで辞書を導入してください。");
    std::ifstream input(style / "voice.json", std::ios::binary);
    if (!input) throw std::runtime_error("voice.json を開けません。一覧を再読み込みしてください。");
    const auto voice = nlohmann::json::parse(input);
    wxDynamicLibrary dll;
    const auto version = nesora::maker::LoadEngine(dll, root, voice);

    using H = NesoraHandle;
    using P = NesoraProsodyHandle;
    const auto error = Symbol<const char*()>(dll, "nesora_get_last_error");
    auto check = [error](int code) {
        if (!code) return;
        const auto* message = error();
        throw std::runtime_error(message && *message ? message : "音声を合成できませんでした。");
    };
    const auto destroy = Symbol<void(H*)>(dll, "nesora_destroy");
    const auto release = Symbol<void(P*)>(dll, "nesora_destroy_prosody");
    std::unique_ptr<H, decltype(destroy)> h(Symbol<H*()>(dll, "nesora_create")(), destroy);
    std::unique_ptr<P, decltype(release)> p(Symbol<P*()>(dll, "nesora_create_prosody")(), release);
    if (!h || !p) throw std::runtime_error("試聴を初期化できません。");

    const auto rules = style / "prosody.json";
    const auto dict = dictionary.string();
    if (fs::exists(rules)) {
        const auto setup = Symbol<int(H*, const char*, const char*)>(dll, "nesora_set_rule_analyzer_from_file");
        check(setup(h.get(), dict.c_str(), rules.u8string().c_str()));
    } else {
        check(Symbol<int(H*, const char*)>(dll, "nesora_set_rule_analyzer")(h.get(), dict.c_str()));
    }
    const auto analyze = Symbol<int(H*, const char*, P*)>(dll, aques ? "nesora_analyze_aques" : "nesora_analyze");
    check(analyze(h.get(), text.c_str(), p.get()));
    const auto frames = Symbol<size_t(const P*)>(dll, "nesora_prosody_get_frame_count")(p.get());
    if (!frames) throw std::runtime_error("読み上げる音がありません。");
    if (frames > 6000) throw std::runtime_error("試聴は30秒までです。文章を短くしてください。");
    check(Symbol<int(H*, const char*)>(dll, "nesora_load_voice_json")(h.get(), voice.dump().c_str()));
    // This API applies the voice pitch adjustment during synthesis, exactly once.
    const auto render = Symbol<const char*(H*, P*, const char*)>(dll, "nesora_synthesize_prosody_to_wav");
    check(render(h.get(), p.get(), output.u8string().c_str()) != nullptr);
    return version;
}
} // namespace

int RunManagerPreview(const wxString& request)
{
    wxLogNull quiet;
    const auto path = fs::u8path(request.utf8_string());
    std::error_code ec;
    if (!path.is_absolute() || !wxFileName(request).GetFullName().StartsWith("nesora-manager-") ||
        !fs::equivalent(path.parent_path(), fs::u8path(wxFileName::GetTempDir().utf8_string()), ec) ||
        fs::is_symlink(path, ec) || !fs::is_regular_file(path, ec)) return 1;
    auto output = path;
    output += ".wav";
    if (fs::exists(output, ec) || fs::is_symlink(output, ec)) return 1;
    std::string result;
    int status = 0;
    try {
        std::ifstream input(path, std::ios::binary);
        result = Synthesize(nlohmann::json::parse(input), output);
    } catch (const std::exception& e) {
        result = e.what();
        status = 2;
    }
    std::ofstream report(path, std::ios::binary | std::ios::trunc);
    report << result;
    report.close();
    return report ? status : 1;
}
