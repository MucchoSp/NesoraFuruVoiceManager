#include "Updates.h"
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <array>
#include <algorithm>
#include <chrono>
#include <stdexcept>

namespace packages::updates {
namespace {
[[noreturn]] void NetworkError()
{
    const auto code = GetLastError();
    if (code == ERROR_WINHTTP_TIMEOUT) throw std::runtime_error("GitHub への接続がタイムアウトしました。");
    if (code == ERROR_WINHTTP_SECURE_FAILURE) throw std::runtime_error("GitHub の証明書を確認できません。");
    throw std::runtime_error("GitHub と通信できません。ネットワークを確認してください（WinHTTP " +
                             std::to_string(code) + "）。");
}

struct Handle {
    HINTERNET value;
    explicit Handle(HINTERNET handle) : value(handle) { if (!value) NetworkError(); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { WinHttpCloseHandle(value); }
};

// Keep redirects disabled in WinHTTP. Only asset requests can follow a
// signed GitHub release-storage URL, never a URL from release metadata.
bool AllowedRedirect(const std::wstring& location)
{
    const std::wstring prefix = L"https://release-assets.githubusercontent.com/";
    const std::wstring legacy = L"https://objects.githubusercontent.com/";
    return (location.rfind(prefix, 0) == 0 || location.rfind(legacy, 0) == 0) &&
           location.find_first_of(L"\\#") == std::wstring::npos &&
           std::all_of(location.begin(), location.end(), [](wchar_t c) { return c > 32 && c < 127; });
}

void Get(const std::string& resource, bool binary, const Progress& progress, const Sink& sink)
{
    std::wstring host = L"api.github.com";
    std::wstring path(resource.begin(), resource.end());
    const Handle session(WinHttpOpen(L"NesoraVoiceManager", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!WinHttpSetTimeouts(session.value, 5000, 5000, 5000, 10000)) NetworkError();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(binary ? 600 : 30);
    for (int hop = 0; !progress.cancel; ++hop) {
        const Handle connection(WinHttpConnect(session.value, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0));
        const Handle request(WinHttpOpenRequest(connection.value, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE));
        DWORD off = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_COOKIES;
        if (!WinHttpSetOption(request.value, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof(off))) NetworkError();
        const auto accept = binary ? L"Accept: application/octet-stream\r\n" : L"Accept: application/vnd.github+json\r\n";
        if (!WinHttpSendRequest(request.value, accept, DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.value, nullptr)) NetworkError();
        DWORD status{}, length = sizeof(status);
        if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &length, WINHTTP_NO_HEADER_INDEX)) NetworkError();
        if (binary && (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)) {
            std::array<wchar_t, 8192> value{};
            length = sizeof(value);
            if (hop >= 2 || !WinHttpQueryHeaders(request.value, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                                 value.data(), &length, WINHTTP_NO_HEADER_INDEX))
                throw std::runtime_error("配布ファイルの転送先を確認できません。");
            const std::wstring url(value.data(), length / sizeof(wchar_t));
            if (!AllowedRedirect(url)) throw std::runtime_error("許可されていない転送先です。");
            const auto slash = url.find('/', 8);
            host = url.substr(8, slash - 8);
            path = url.substr(slash);
            continue;
        }
        if (status == 403 || status == 429)
            throw std::runtime_error("GitHub のアクセス制限です。時間を置いて再確認してください（HTTP " +
                                     std::to_string(status) + "）。");
        if (status == 404) throw std::runtime_error(binary ? "配布ファイルが見つかりません。再確認してください。" :
                                                           "公開リポジトリが見つかりません（HTTP 404）。");
        if (status != 200) throw std::runtime_error("GitHub の応答が正常ではありません（HTTP " + std::to_string(status) + "）。");
        std::array<char, 65536> buffer;
        while (!progress.cancel) {
            if (std::chrono::steady_clock::now() > deadline) throw std::runtime_error("受信がタイムアウトしました。");
            DWORD bytes{};
            if (!WinHttpReadData(request.value, buffer.data(), static_cast<DWORD>(buffer.size()), &bytes)) NetworkError();
            if (!bytes) break;
            sink(buffer.data(), bytes);
        }
        return;
    }
}
} // namespace

std::string GitHubReleases(const std::string& repository, unsigned page, const Progress& progress)
{
    const auto resource = "/repos/MucchoSp/" + repository + "/releases?per_page=100&page=" + std::to_string(page);
    std::string body;
    Get(resource, false, progress, [&](const char* data, size_t bytes) {
        if (body.size() + bytes > 8 * 1024 * 1024) throw std::runtime_error("GitHub の応答が大きすぎます。");
        body.append(data, bytes);
    });
    return body;
}

void GitHubAsset(const std::string& repo, std::uint64_t id, const Progress& progress, const Sink& sink)
{
    Get("/repos/" + repo + "/releases/assets/" + std::to_string(id), true, progress, sink);
}
}
