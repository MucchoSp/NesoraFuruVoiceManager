// SPDX-License-Identifier: MIT
#pragma once
#include "NesoraDialogs.h"
#ifdef _WIN32
#include "NesoraWaveExport.h"
#endif
#include <NesoraWave.h>
#include <wx/filedlg.h>
#include <wx/sound.h>
#include <cstring>
#include <memory>

namespace nesora::makerui {
// Capture the labels with the synthesis request. The document can change before it finishes.
struct PreviewSource {
    wxString name, setting, text;
    bool linked = false;

    wxString Label() const
    {
        return setting + (linked ? wxS("・制作器連携") : wxS(""));
    }

    wxString Filename() const
    {
        wxString stem = name.Left(72);
        stem.Replace(" / ", "_");
        const wxString invalid = wxS("\\/:*?\"<>|");
        for (size_t i = 0; i < stem.size(); ++i) {
            const wxUniChar ch = stem[i];
            if (ch < 32 || invalid.Find(ch) != wxNOT_FOUND) stem[i] = '_';
        }
        return wxS("試聴_") + stem + "_" + Label() + ".wav";
    }
};

class PreviewWave {
    std::string bytes_;
    PreviewSource source_;
    std::unique_ptr<wxSound> sound_;
    int durationMs_ = 0;
    wxString directory_;

public:
    bool Available() const { return !bytes_.empty(); }
    bool Playing() const { return sound_ != nullptr; }
    int DurationMs() const { return durationMs_; }

    void Stop()
    {
        if (sound_) {
            wxSound::Stop();
            sound_.reset();
        }
    }

    void Clear()
    {
        Stop();
        bytes_.clear();
        source_ = {};
        durationMs_ = 0;
    }

    // Both workers emit the same fixed-header PCM format. Never replace the last
    // successful preview with a failed request or with a graph-only analysis.
    bool Play(std::string bytes, PreviewSource source)
    {
        WavHeader header;
        if (bytes.size() <= sizeof(header)) return false;
        std::memcpy(&header, bytes.data(), sizeof(header));
        if (std::memcmp(header.chunkId, "RIFF", 4) || std::memcmp(header.format, "WAVE", 4) ||
            std::memcmp(header.subchunk1Id, "fmt ", 4) || std::memcmp(header.subchunk2Id, "data", 4) ||
            header.chunkSize != bytes.size() - 8 || header.subchunk2Size != bytes.size() - sizeof(header) ||
            header.subchunk1Size != 16 || header.audioFormat != 1 || header.numChannels != 1 ||
            header.bitsPerSample != 16 || header.blockAlign != 2 || header.subchunk2Size % 2 ||
            !header.byteRate || header.byteRate != 2ULL * header.sampleRate) return false;
        Stop();
        auto sound = std::make_unique<wxSound>(bytes.size(), bytes.data());
        if (!sound->IsOk() || !sound->Play(wxSOUND_ASYNC)) return false;
        sound_ = std::move(sound);
        bytes_ = std::move(bytes);
        source_ = std::move(source);
        durationMs_ = int((1000ULL * header.subchunk2Size + header.byteRate - 1) / header.byteRate);
        return true;
    }

    wxString Description() const
    {
        return source_.name + wxS("（") + source_.Label() + wxS("）") +
            wxString::Format(wxS("　%.2f 秒\n"), durationMs_ / 1000.) + source_.text;
    }

    void Export(wxWindow* owner)
    {
        if (!Available()) return;
        wxFileDialog picker(owner, wxS("試聴音声のWAV書き出し — ") + source_.Label(), directory_,
                            source_.Filename(), wxS("WAV ファイル (*.wav)|*.wav"), wxFD_SAVE);
        if (picker.ShowModal() != wxID_OK) return;
        wxString filename = picker.GetPath();
        if (!filename.Lower().EndsWith(".wav")) filename += ".wav";
        namespace fs = std::filesystem;
        try {
            const auto path = fs::u8path(filename.utf8_string());
#ifdef _WIN32
            const auto previous = wave_export::Inspect(path);
            if (previous && !dialogs::Overwrite(owner, filename)) return;
            wave_export::Save(path, bytes_, previous);
#else
            // Existing audio can be much larger than a preview. Check metadata
            // before publishing instead of reading the whole destination.
            auto revision = [&]() -> std::optional<std::pair<fs::file_time_type, std::uintmax_t>> {
                const auto status = fs::symlink_status(path);
                if (!fs::exists(status)) return std::nullopt;
                if (!fs::is_regular_file(status)) throw std::runtime_error("通常のファイルを指定してください。");
                return std::make_pair(fs::last_write_time(path), fs::file_size(path));
            };
            const auto previous = revision();
            if (previous && !dialogs::Overwrite(owner, filename)) return;
            wxLogNull quiet;
            wxTempFile file(filename);
            if (!file.IsOpened() || !file.Write(bytes_.data(), bytes_.size()))
                throw std::runtime_error("WAV ファイルを書き込めません。");
            if (revision() != previous)
                throw std::runtime_error("確認中に保存先が変更されたため、書き出しを中止しました。");
            if (!file.Commit()) throw std::runtime_error("WAV ファイルを保存できません。");
#endif
            directory_ = picker.GetDirectory();
            feedback::Info(owner, wxS("試聴音声を書き出しました。　") + filename);
        } catch (const std::exception& e) {
            feedback::Error(owner, wxS("試聴音声を書き出せません"), wxString::FromUTF8(e.what()),
                            wxS("保存先と空き容量、書き込み権限を確認してください。セキュリティ警告が出た場合は操作を中止してください。"), filename);
        }
    }
};
}
