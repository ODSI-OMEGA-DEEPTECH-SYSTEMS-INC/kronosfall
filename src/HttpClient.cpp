// HttpClient — minimal HTTP/HTTPS client over WinHTTP.
#include "HttpClient.h"

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "shell32.lib")
#endif

#include <algorithm>
#include <vector>

namespace {

static constexpr size_t MAX_RESPONSE_BYTES = 1024 * 1024; // 1 MiB cap

bool hasCrlfOrNull(const std::string& s) {
    for (char c : s) {
        if (c == '\r' || c == '\n' || c == '\0') return true;
    }
    return false;
}

bool isSafeBrowserUrl(const std::string& url) {
    // Enforce strict https:// scheme.
    if (url.rfind("https://", 0) != 0) return false;
    // Must have a non-empty host before path/query/fragment.
    size_t hostStart = 8;
    size_t hostEnd = url.find_first_of("/?#", hostStart);
    if (hostEnd == hostStart || hostStart >= url.size()) return false;
    // Reject whitespace, control chars, quotes, backslashes, and shell/HTML metachars.
    for (unsigned char c : url) {
        if (c <= 0x20 || c == 0x7f) return false;
        if (c == '"' || c == '\'' || c == '\\' || c == '<' || c == '>' || c == '`') return false;
    }
    return true;
}

#ifdef _WIN32
std::wstring widen(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

HttpResponse request(const std::string& method, const std::string& host, int port,
                     const std::string& path, const std::string& body,
                     const std::string& bearer, bool useTls) {
    HttpResponse out;

    // Prevent CRLF/header injection and invalid ports before touching WinHTTP.
    if (host.empty() || port < 1 || port > 65535) return out;
    if (hasCrlfOrNull(host) || hasCrlfOrNull(path) || hasCrlfOrNull(bearer)) return out;

    HINTERNET hSession = WinHttpOpen(L"KronosfallClient/1.0",
                                     WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return out;
    // Timeouts (ms): resolve / connect / send / receive.
    WinHttpSetTimeouts(hSession, 4000, 4000, 5000, 5000);

    HINTERNET hConnect = WinHttpConnect(hSession, widen(host).c_str(), (INTERNET_PORT)port, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); return out; }

    std::wstring wmethod = widen(method);
    std::wstring wpath   = widen(path);
    DWORD flags = useTls ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, wmethod.c_str(), wpath.c_str(),
                                            nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return out; }

    // Disable automatic HTTP redirects for JSON API calls (prevents token leakage/SSRF).
    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    std::wstring headers = L"Content-Type: application/json\r\n";
    if (!bearer.empty()) headers += L"Authorization: Bearer " + widen(bearer) + L"\r\n";

    BOOL ok = WinHttpSendRequest(hRequest, headers.c_str(), (DWORD)-1L,
                                 (LPVOID)(body.empty() ? nullptr : body.data()),
                                 (DWORD)body.size(), (DWORD)body.size(), 0);
    if (ok) ok = WinHttpReceiveResponse(hRequest, nullptr);

    if (ok) {
        DWORD code = 0, sz = sizeof(code);
        WinHttpQueryHeaders(hRequest,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
        out.status = (int)code;

        while (out.body.size() < MAX_RESPONSE_BYTES) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(hRequest, &avail) || avail == 0) break;
            size_t remaining = MAX_RESPONSE_BYTES - out.body.size();
            DWORD chunkSize = (DWORD)std::min<size_t>(avail, std::min<size_t>(65536, remaining));
            std::vector<char> buf(chunkSize);
            DWORD read = 0;
            if (!WinHttpReadData(hRequest, buf.data(), chunkSize, &read) || read == 0) break;
            out.body.append(buf.data(), read);
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return out;
}
#endif // _WIN32

} // namespace

namespace HttpClient {

HttpResponse get(const std::string& host, int port, const std::string& path,
                 const std::string& bearer, bool useTls) {
#ifdef _WIN32
    return request("GET", host, port, path, "", bearer, useTls);
#else
    (void)host; (void)port; (void)path; (void)bearer; (void)useTls;
    return {};
#endif
}

HttpResponse post(const std::string& host, int port, const std::string& path,
                  const std::string& jsonBody, const std::string& bearer, bool useTls) {
#ifdef _WIN32
    return request("POST", host, port, path, jsonBody, bearer, useTls);
#else
    (void)host; (void)port; (void)path; (void)jsonBody; (void)bearer; (void)useTls;
    return {};
#endif
}

bool openBrowser(const std::string& url) {
    if (!isSafeBrowserUrl(url)) return false;
#ifdef _WIN32
    HINSTANCE res = ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(res) > 32;
#else
    return false;
#endif
}

} // namespace HttpClient
