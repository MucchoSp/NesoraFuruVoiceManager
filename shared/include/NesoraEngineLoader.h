// SPDX-License-Identifier: MIT
#pragma once

#include "NesoraEngineSelection.h"
#include <wx/dynlib.h>

namespace nesora::maker {
inline std::string LoadEngine(wxDynamicLibrary& dll, const fs::path& root, const nlohmann::json& voice)
{
    if (!root.is_absolute())
        throw std::runtime_error("音諳の場所が未登録です。本体フォルダーでボイスマネージャーを起動してください。");
    const auto engines = root / "nesora";
    const auto filename = fs::u8path(wxDynamicLibrary::CanonicalizeName("NesoraFuruLib").utf8_string());
    const auto candidates = Candidates(root, filename, voice);
    for (const auto& candidate : candidates) {
        const auto& dir = candidate.second;
        if (!dll.Load(wxString::FromUTF8((dir / filename).u8string()), wxDL_VERBATIM | wxDL_NOW)) continue;
        const auto abi = reinterpret_cast<unsigned int (*)()>(dll.GetSymbol("nesora_get_abi_version"));
        const auto version = reinterpret_cast<const char* (*)()>(dll.GetSymbol("nesora_get_version"));
        const char* actual = abi && abi() == 1 && version ? version() : nullptr;
        if (actual && dir.filename().u8string() == actual &&
            dll.HasSymbol("nesora_set_rule_analyzer") && dll.HasSymbol("nesora_set_rule_analyzer_from_file") &&
            dll.HasSymbol("nesora_prosody_export_json") && dll.HasSymbol("nesora_synthesize_not_adjust_pitch"))
            return actual;
        dll.Unload();
    }
    throw std::runtime_error("使用できる音諳本体がありません。声の最低対応版と次のフォルダーを確認してください。\n" +
                             engines.u8string());
}
} // namespace nesora::maker
