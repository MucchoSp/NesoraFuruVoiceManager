// SPDX-License-Identifier: MIT
#pragma once

#include "NesoraTheme.h"
#include <wx/wx.h>
#include <wx/artprov.h>
#include <wx/statusbr.h>
#include <algorithm>

namespace nesora::feedback {
inline wxStatusBar* Bar(wxWindow* owner)
{
    for (auto* win = owner; win; win = win->GetParent())
        if (auto* frame = dynamic_cast<wxFrame*>(win)) return frame->GetStatusBar();
    return nullptr;
}

inline void Context(wxWindow* owner, const wxString& text)
{
    if (auto* bar = Bar(owner)) {
        if (bar->GetStatusText(1) == text) return;
        const int width = bar->GetTextExtent(text).x + bar->FromDIP(38);
        const int widths[] = {-1, std::min(width, bar->FromDIP(282))};
        bar->SetStatusWidths(2, widths);
        bar->SetStatusText(text, 1);
    }
}

inline void Install(wxFrame* frame, bool maker)
{
    frame->CreateStatusBar(2, wxSTB_SIZEGRIP | wxSTB_ELLIPSIZE_END | wxSTB_SHOW_TIPS);
    frame->GetStatusBar()->SetFont(theme::Font(theme::Type::Note));
    frame->SetStatusBarPane(-1);
    Context(frame, maker ? wxS("使用本体　未読み込み") : wxS("キャラクター"));
}

inline void Info(wxWindow* owner, const wxString& message)
{
    if (auto* bar = Bar(owner)) bar->SetStatusText(message, 0);
}

inline void Synthesizing(wxWindow* owner) { Info(owner, wxS("音声を合成しています…")); }
inline void Playing(wxWindow* owner) { Info(owner, wxS("音声を再生しています…")); }
inline void Stopped(wxWindow* owner) { Info(owner, wxS("読み上げを停止しました。")); }
inline void Completed(wxWindow* owner) { Info(owner, wxS("読み上げが完了しました。")); }

struct Problem {
    wxString title, reason, action, details;
    wxString Summary() const { return title + wxS("。") + reason; }
};

inline Problem Explain(const wxString& title, const wxString& raw, const wxString& action,
                       const wxString& context = {})
{
    const auto line = raw.BeforeFirst('\n').Trim().Trim(false);
    Problem p{title, line, action, raw};
    if (!context.empty() && !raw.Contains(context)) p.details += "\n\n" + context;
    if (line.StartsWith("[json.exception.parse_error")) {
        p.reason = wxS("JSON の構文に誤りがあります。");
        p.action = wxS("詳細に表示される位置の前後に、括弧やカンマの抜けがないか確認してください。");
    } else if (line.StartsWith("[json.exception")) {
        p.reason = wxS("JSON の項目や値の形式が正しくありません。");
    } else if (line.Contains("filesystem error") || line.Contains("filesystem_error") ||
               line.StartsWith("open:") || line.StartsWith("rename:") || line.StartsWith("copy_file:")) {
        p.reason = wxS("ファイルまたはフォルダーにアクセスできません。");
        p.action = wxS("場所とアクセス権を確認し、ファイルを使用中のアプリを閉じてください。");
    } else if (line.empty() || line.size() > 110 || line.Contains(wxS(":\\"))) {
        p.reason = wxS("処理中にエラーが発生しました。詳細を確認してください。");
    } else {
        // Many existing diagnostics already contain a specific recovery step.
        const auto end = line.find(wxS("。"));
        if (end != wxString::npos && end + 1 < line.size() &&
            (line.Contains(wxS("ください")) || line.Contains(wxS("できます")))) {
            p.reason = line.Left(end + 1);
            p.action = line.Mid(end + 1);
        }
    }
    return p;
}

inline Problem PreviewProblem(const wxString& raw, bool listen, const wxString& context)
{
    auto p = Explain(listen ? wxS("音声を合成できません") : wxS("韻律を解析できません"),
                     raw, wxS("試聴文の入力形式と、声・韻律の設定を確認してください。"), context);
    const auto line = raw.BeforeFirst('\n');
    if (line.Contains(wxS("音諳本体がありません")) || line.Contains(wxS("対応版の音諳"))) {
        p.reason = wxS("使用できる音諳本体が見つかりません。");
        p.action = wxS("ボイスマネージャーの「本体」タブで、声の最低対応版を満たす本体を導入してください。");
    } else if (line.Contains("Cannot load Open JTalk dictionary")) {
        p.reason = wxS("Open JTalk の辞書を読み込めませんでした。");
        p.action = wxS("ボイスマネージャーで辞書の導入状況を確認し、必要に応じて修復してください。");
    } else if (line.StartsWith("nesora_analyze_aques:")) {
        p.reason = wxS("AquesTalk 記法の試聴文を解析できませんでした。");
        p.action = wxS("カタカナとアクセント記号を確認してください。通常の文章を読むときは「通常文」を選びます。");
    } else if (line.StartsWith("nesora_analyze:")) {
        p.reason = wxS("試聴文の読み方を解析できませんでした。");
        p.action = wxS("入力形式を確認し、文章を短く区切って試してください。");
    } else if (line.StartsWith("nesora_load_voice") || line.StartsWith("nesora_prosody_apply_voice:")) {
        p.reason = wxS("音諳本体が声の設定を読み取れませんでした。");
        p.action = wxS("声のファイル形式と、使用している本体の対応バージョンを確認してください。");
    } else if (line.StartsWith("nesora_set_rule_analyzer")) {
        p.reason = wxS("辞書または韻律の設定を読み込めませんでした。");
        p.action = wxS("Open JTalk の辞書と prosody.json の内容を確認してください。");
    } else if (line.StartsWith("nesora_")) {
        p.reason = wxS("音諳本体で試聴用データを生成できませんでした。");
    } else if (line.Contains("1023") || line.Contains(wxS("読める長さ"))) {
        p.reason = wxS("試聴文の長さが制限を超えています。");
        p.action = wxS("試聴文を UTF-8 で 1023 バイト以内に短くしてください。");
    } else if (line.Contains(wxS("読み上げる音がありません"))) {
        p.action = wxS("読み上げる文字を入力し、通常文か AquesTalk 記法を選び直してください。");
    } else if (line.Contains(wxS("一時ファイル")) || line.Contains(wxS("作業用ファイル"))) {
        p.action = wxS("一時フォルダーの空き容量と書き込み権限を確認してください。");
    }
    return p;
}

// Wrap Japanese text even when there are no spaces between words.
inline wxString Wrap(wxWindow* window, const wxString& text, int width)
{
    wxString result, line;
    for (const auto ch : text) {
        if (ch == '\n' || (!line.empty() && window->GetTextExtent(line + ch).x > width)) {
            result += line + "\n";
            line.clear();
        }
        if (ch != '\n') line += ch;
    }
    return result + line;
}

// Common message layout. Keep the action row visible even for long paths and diagnostics.
inline wxBoxSizer* MessageBody(wxDialog& dialog, const wxArtID& icon, const wxString& title,
                               const wxString& message, const wxString& action = {})
{
    theme::Page(&dialog);
    const int inset = dialog.FromDIP(theme::inset);
    const int width = std::min(dialog.FromDIP(460), wxGetClientDisplayRect().width - 10 * inset);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(new wxStaticBitmap(&dialog, wxID_ANY, wxArtProvider::GetBitmap(icon, wxART_MESSAGE_BOX)),
             0, wxRIGHT, inset);
    auto* body = new wxBoxSizer(wxVERTICAL);
    auto line = [&](const wxString& text, theme::Type type) {
        if (text.empty()) return;
        auto* label = theme::Label(&dialog, {}, type);
        label->SetLabelText(Wrap(label, text, width));
        if (label->GetBestSize().y > dialog.FromDIP(196)) {
            label->Destroy();
            auto* view = new wxTextCtrl(&dialog, wxID_ANY, text, wxDefaultPosition,
                                       wxSize(width, dialog.FromDIP(180)), wxTE_MULTILINE | wxTE_READONLY);
            theme::Paint(view, theme::Surface::Content);
            body->Add(view, 1, wxEXPAND | wxBOTTOM, inset);
        } else {
            body->Add(label, 0, wxBOTTOM, inset);
        }
    };
    line(title, theme::Type::Section);
    line(message, theme::Type::Body);
    line(action, theme::Type::Body);
    row->Add(body, 1, wxEXPAND);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(row, 0, wxEXPAND);
    return layout;
}

inline void Show(wxWindow* owner, const Problem& p, bool expanded = false)
{
    Info(owner, p.Summary());
    wxDialog dialog(owner, wxID_ANY, p.title, wxDefaultPosition, wxDefaultSize,
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    auto* layout = MessageBody(dialog, wxART_ERROR, p.title, p.reason, p.action);
    auto* details = new wxTextCtrl(&dialog, wxID_ANY, p.details, wxDefaultPosition,
                                   dialog.FromDIP(wxSize(400, 140)), wxTE_MULTILINE | wxTE_READONLY);
    details->SetName(wxS("エラーの詳細"));
    details->SetFont(theme::Font(theme::Type::Note));
    theme::Paint(details, theme::Surface::Content);
    layout->Add(details, 1, wxEXPAND | wxBOTTOM, dialog.FromDIP(theme::inset));
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* toggle = theme::Button(&dialog, wxS("詳細を表示"));
    auto* close = theme::Button(&dialog, wxS("閉じる"), wxID_CANCEL);
    buttons->Add(toggle);
    buttons->AddStretchSpacer();
    buttons->Add(close);
    layout->Add(buttons, 0, wxEXPAND);
    auto* page = theme::Padded(&dialog, layout);
    dialog.SetSizer(page);
    auto setExpanded = [&](bool show) {
        details->Show(show);
        toggle->SetLabel(show ? wxS("詳細を隠す") : wxS("詳細を表示"));
        dialog.SetMinSize(wxDefaultSize);
        page->SetSizeHints(&dialog);
        dialog.Layout();
        dialog.CentreOnParent();
    };
    toggle->Show(!p.details.empty() && p.details != p.reason);
    toggle->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) { setExpanded(!details->IsShown()); });
    setExpanded(expanded && toggle->IsShown());
    close->SetDefault();
    close->SetFocus();
    dialog.ShowModal();
}

inline void Error(wxWindow* owner, const wxString& title, const wxString& raw, const wxString& action,
                  const wxString& context = {})
{
    Show(owner, Explain(title, raw, action, context));
}

inline void PlaybackError(wxWindow* owner, const wxString& context)
{
    Error(owner, wxS("音声を再生できません"), wxS("合成した音声の再生を開始できませんでした。"),
          wxS("Windows のサウンド設定で出力デバイスを確認してください。"), context);
}
}
