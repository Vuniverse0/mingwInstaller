#include "Http.hpp"
#include "../core/Error.hpp"
#include "version.hpp"

#include <windows.h>
#include <winhttp.h>

#include <ctime>
#include <vector>

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif

namespace {
class Handle {
public:
    explicit Handle(HINTERNET h = nullptr) : h_(h) {}
    ~Handle() { if (h_) WinHttpCloseHandle(h_); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    operator HINTERNET() const { return h_; }
private:
    HINTERNET h_;
};

[[noreturn]] void failNetwork(const char* step)
{
    const DWORD code = GetLastError();
    ErrorCode kind = ErrorCode::NoConnection;
    switch (code) {
    case ERROR_WINHTTP_TIMEOUT: kind = ErrorCode::Timeout; break;
    case ERROR_WINHTTP_SECURE_FAILURE:
    case ERROR_WINHTTP_SECURE_CHANNEL_ERROR:
    case ERROR_WINHTTP_SECURE_CERT_DATE_INVALID:
    case ERROR_WINHTTP_SECURE_CERT_CN_INVALID:
    case ERROR_WINHTTP_SECURE_INVALID_CA:
    case ERROR_WINHTTP_SECURE_CERT_REV_FAILED:
    case ERROR_WINHTTP_SECURE_CERT_REVOKED:
    case ERROR_WINHTTP_SECURE_INVALID_CERT:
    case ERROR_WINHTTP_SECURE_CERT_WRONG_USAGE: kind = ErrorCode::SecureConnection; break;
    case ERROR_WINHTTP_INVALID_SERVER_RESPONSE: kind = ErrorCode::BadResponse; break;
    case ERROR_NOT_ENOUGH_MEMORY: kind = ErrorCode::OutOfMemory; break;
    default: break;
    }
    throw Error(kind, std::string(step) + " (WinHTTP error " + std::to_string(code) + ")");
}

std::wstring ascii(const std::string& s) { return std::wstring(s.begin(), s.end()); }

HINTERNET openSession()
{
    const std::wstring agent = L"mingwInstaller/" + ascii(INSTALLER_VERSION);
    HINTERNET h = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    if (!h)  // before Windows 8.1
        h = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    return h;
}

/// One GET request with its answer headers received.
class Request {
public:
    Request(const std::string& url, std::uint64_t from) : session_(openSession())
    {
        if (!session_) failNetwork("Starting the network");
        WinHttpSetTimeouts(session_, 15000, 15000, 20000, 20000);
        // Older Windows versions do not know TLS 1.3 and refuse the whole value.
        DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
        if (!WinHttpSetOption(session_, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls)) {
            tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
            WinHttpSetOption(session_, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls);
        }

        const std::wstring wide = ascii(url);
        URL_COMPONENTS parts{};
        parts.dwStructSize = sizeof parts;
        parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
        if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts)) throw Error(ErrorCode::BadResponse, "Bad address: " + url);
        const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
        // Plain http is accepted only for the local test server.
        if (!secure && host != L"127.0.0.1") throw Error(ErrorCode::SecureConnection, "Not a secure address: " + url);

        connection_ = WinHttpConnect(session_, host.c_str(), parts.nPort, 0);
        if (!connection_) failNetwork("Connecting");
        request_ = WinHttpOpenRequest(connection_, L"GET", parts.lpszUrlPath, nullptr, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
        if (!request_) failNetwork("Preparing the request");

        std::wstring headers = L"X-GitHub-Api-Version: 2022-11-28\r\n";
        if (from) headers += L"Range: bytes=" + std::to_wstring(from) + L"-\r\n";
        if (!WinHttpSendRequest(request_, headers.c_str(), DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0))
            failNetwork("Sending the request");
        if (!WinHttpReceiveResponse(request_, nullptr)) failNetwork("Waiting for the answer");

        DWORD size = sizeof status;
        WinHttpQueryHeaders(request_, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
        const std::string len = header(L"Content-Length");
        if (!len.empty()) length = std::strtoull(len.c_str(), nullptr, 10);
    }
    ~Request()
    {
        if (request_) WinHttpCloseHandle(request_);
        if (connection_) WinHttpCloseHandle(connection_);
    }
    Request(const Request&) = delete;
    Request& operator=(const Request&) = delete;

    DWORD status = 0;
    std::uint64_t length = 0;  ///< 0 when the server did not say

    std::string header(const wchar_t* name) const
    {
        wchar_t text[256];
        DWORD size = sizeof text;
        if (!WinHttpQueryHeaders(request_, WINHTTP_QUERY_CUSTOM, name, text, &size, WINHTTP_NO_HEADER_INDEX)) return {};
        std::string out;
        for (const wchar_t* c = text; *c; ++c) out += *c < 128 ? char(*c) : '?';
        return out;
    }
    /// 0 at the end.
    std::size_t read(char* data, std::size_t size)
    {
        DWORD got = 0;
        if (!WinHttpReadData(request_, data, DWORD(size), &got)) failNetwork("Receiving data");
        return got;
    }

    [[noreturn]] void failStatus(const std::string& url) const
    {
        const std::string text = "HTTP " + std::to_string(status) + " for " + url;
        if ((status == 403 && header(L"X-RateLimit-Remaining") == "0") || status == 429) {
            std::string when;
            const long long reset = std::strtoll(header(L"X-RateLimit-Reset").c_str(), nullptr, 10);
            const long long wait = reset - static_cast<long long>(std::time(nullptr));
            if (reset && wait > 0) when = ". The limit resets in about " + std::to_string(wait / 60 + 1) + " min";
            throw Error(ErrorCode::RateLimited, text + when);
        }
        if (status == 407) throw Error(ErrorCode::NoConnection, text + " (the proxy asks for a password)");
        throw Error(ErrorCode::HttpStatus, text);
    }
private:
    Handle session_;
    HINTERNET connection_ = nullptr, request_ = nullptr;
};

void stopIf(const std::atomic<bool>& cancel) { if (cancel) throw Error(ErrorCode::Cancelled, "Cancelled"); }

class File {
public:
    explicit File(const std::filesystem::path& path)
        : h_(CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr))
    {
        if (h_ == INVALID_HANDLE_VALUE) fail("Can't create the temporary file");
    }
    ~File() { CloseHandle(h_); }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    void write(const char* data, std::size_t size)
    {
        DWORD n = 0;
        if (!WriteFile(h_, data, DWORD(size), &n, nullptr) || n != size) fail("Can't write the temporary file");
    }
    void restart()
    {
        LARGE_INTEGER zero{};
        SetFilePointerEx(h_, zero, nullptr, FILE_BEGIN);
        SetEndOfFile(h_);
    }
private:
    [[noreturn]] static void fail(const char* what)
    {
        const DWORD code = GetLastError();
        throw Error(code == ERROR_DISK_FULL || code == ERROR_HANDLE_DISK_FULL ? ErrorCode::DiskFull
                    : code == ERROR_ACCESS_DENIED ? ErrorCode::AccessDenied : ErrorCode::WriteFailed,
                    std::string(what) + " (system error " + std::to_string(code) + ")");
    }
    HANDLE h_;
};
}

std::string http::get(const std::string& url, const std::atomic<bool>& cancel)
{
    stopIf(cancel);
    Request request(url, 0);
    if (request.status != 200) request.failStatus(url);
    std::string body;
    std::vector<char> buffer(1 << 16);
    while (const std::size_t n = request.read(buffer.data(), buffer.size())) {
        stopIf(cancel);
        body.append(buffer.data(), n);
        if (body.size() > (64u << 20)) throw Error(ErrorCode::BadResponse, "The answer is too large");
    }
    if (request.length && body.size() != request.length)
        throw Error(ErrorCode::DownloadIncomplete, "Received " + std::to_string(body.size()) + " of " + std::to_string(request.length) + " bytes");
    return body;
}

void http::download(const std::string& url, const std::filesystem::path& path, std::uint64_t expected,
                    const std::atomic<bool>& cancel, const std::function<void(std::uint64_t, std::uint64_t)>& progress)
{
    File file(path);
    std::vector<char> buffer(1 << 17);
    std::uint64_t done = 0, total = expected;
    constexpr int kAttempts = 5;

    for (int failures = 0;;) {
        const std::uint64_t before = done;
        try {
            stopIf(cancel);
            Request request(url, done);
            if (done && request.status == 200) { file.restart(); done = 0; }  // server ignored the range
            else if (request.status != (done ? 206u : 200u)) request.failStatus(url);
            if (!total && request.length) total = done + request.length;
            while (const std::size_t n = request.read(buffer.data(), buffer.size())) {
                stopIf(cancel);
                file.write(buffer.data(), n);
                progress(done += n, total);
                if (total && done > total) throw Error(ErrorCode::ChecksumMismatch, "The file is larger than announced");
            }
            if (!total || done == total) return;
            throw Error(ErrorCode::DownloadIncomplete, "Received " + std::to_string(done) + " of " + std::to_string(total) + " bytes");
        } catch (const Error& e) {
            const bool temporary = e.code() == ErrorCode::NoConnection || e.code() == ErrorCode::Timeout ||
                                   e.code() == ErrorCode::DownloadIncomplete;
            if (done > before) failures = 0;  // there was progress: keep going
            if (!temporary || ++failures >= kAttempts) throw;
            for (int i = 0; i < 10 * failures; ++i) { stopIf(cancel); Sleep(100); }
        }
    }
}
