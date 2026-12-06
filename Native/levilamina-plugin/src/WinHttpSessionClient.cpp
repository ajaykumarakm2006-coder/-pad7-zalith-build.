#include "WinHttpSessionClient.h"

#include <cstddef>
#include <string>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace native_java_gateway {
namespace {

#ifdef _WIN32

constexpr std::size_t MaxHttpBodyBytes = 1024U * 1024U;

class ScopedWinHttpHandle final {
public:
    explicit ScopedWinHttpHandle(HINTERNET handle = nullptr) noexcept : mHandle(handle) {}
    ~ScopedWinHttpHandle() {
        if (mHandle != nullptr) {
            WinHttpCloseHandle(mHandle);
        }
    }

    ScopedWinHttpHandle(ScopedWinHttpHandle const&) = delete;
    ScopedWinHttpHandle& operator=(ScopedWinHttpHandle const&) = delete;

    [[nodiscard]] HINTERNET get() const noexcept { return mHandle; }
    [[nodiscard]] explicit operator bool() const noexcept { return mHandle != nullptr; }

private:
    HINTERNET mHandle{nullptr};
};

[[nodiscard]] std::string winHttpError(char const* operation) {
    return std::string(operation) + " failed (WinHTTP error " +
        std::to_string(GetLastError()) + ")";
}

#endif

} // namespace

native::auth::JavaHttpResponse WinHttpSessionClient::get(std::string const& url) {
    native::auth::JavaHttpResponse response;

#ifdef _WIN32
    // The verifier only generates an ASCII URL containing percent-encoded
    // query values. Reject non-ASCII bytes rather than lossy-converting them.
    if (url.empty() || url.size() > 4096U) {
        response.transport_error = "HTTPS URL is empty or exceeds the supported length";
        return response;
    }
    for (unsigned char value : url) {
        if (value > 0x7FU) {
            response.transport_error = "HTTPS URL contains a non-ASCII byte";
            return response;
        }
    }

    const std::wstring wideUrl(url.begin(), url.end());
    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);
    components.dwSchemeLength = static_cast<DWORD>(-1);
    components.dwHostNameLength = static_cast<DWORD>(-1);
    components.dwUrlPathLength = static_cast<DWORD>(-1);
    components.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(
            wideUrl.c_str(),
            static_cast<DWORD>(wideUrl.size()),
            0U,
            &components
        )) {
        response.transport_error = winHttpError("WinHttpCrackUrl");
        return response;
    }
    if (components.nScheme != INTERNET_SCHEME_HTTPS ||
        components.dwHostNameLength == 0U) {
        response.transport_error = "Only HTTPS session-server URLs are permitted";
        return response;
    }

    const std::wstring host(
        components.lpszHostName, components.dwHostNameLength
    );
    std::wstring path(
        components.lpszUrlPath, components.dwUrlPathLength
    );
    if (components.dwExtraInfoLength != 0U) {
        path.append(components.lpszExtraInfo, components.dwExtraInfoLength);
    }
    if (path.empty()) {
        path = L"/";
    }

    ScopedWinHttpHandle session(WinHttpOpen(
        L"NativeJavaGateway/0.1",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0U
    ));
    if (!session) {
        response.transport_error = winHttpError("WinHttpOpen");
        return response;
    }
    if (!WinHttpSetTimeouts(session.get(), 5000, 5000, 8000, 8000)) {
        response.transport_error = winHttpError("WinHttpSetTimeouts");
        return response;
    }

    ScopedWinHttpHandle connection(WinHttpConnect(
        session.get(), host.c_str(), components.nPort, 0U
    ));
    if (!connection) {
        response.transport_error = winHttpError("WinHttpConnect");
        return response;
    }

    ScopedWinHttpHandle request(WinHttpOpenRequest(
        connection.get(),
        L"GET",
        path.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        WINHTTP_FLAG_SECURE
    ));
    if (!request) {
        response.transport_error = winHttpError("WinHttpOpenRequest");
        return response;
    }

    constexpr wchar_t AcceptHeader[] = L"Accept: application/json\r\n";
    if (!WinHttpAddRequestHeaders(
            request.get(),
            AcceptHeader,
            static_cast<DWORD>(-1),
            WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE
        )) {
        response.transport_error = winHttpError("WinHttpAddRequestHeaders");
        return response;
    }

    if (!WinHttpSendRequest(
            request.get(),
            WINHTTP_NO_ADDITIONAL_HEADERS,
            0U,
            WINHTTP_NO_REQUEST_DATA,
            0U,
            0U,
            0U
        )) {
        response.transport_error = winHttpError("WinHttpSendRequest");
        return response;
    }
    if (!WinHttpReceiveResponse(request.get(), nullptr)) {
        response.transport_error = winHttpError("WinHttpReceiveResponse");
        return response;
    }

    DWORD statusCode = 0U;
    DWORD statusBytes = sizeof(statusCode);
    if (!WinHttpQueryHeaders(
            request.get(),
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode,
            &statusBytes,
            WINHTTP_NO_HEADER_INDEX
        )) {
        response.transport_error = winHttpError("WinHttpQueryHeaders(status)");
        return response;
    }
    response.status_code = static_cast<int>(statusCode);

    for (;;) {
        DWORD available = 0U;
        if (!WinHttpQueryDataAvailable(request.get(), &available)) {
            response.transport_error = winHttpError("WinHttpQueryDataAvailable");
            response.body.clear();
            return response;
        }
        if (available == 0U) {
            break;
        }
        if (static_cast<std::size_t>(available) >
            MaxHttpBodyBytes - response.body.size()) {
            response.transport_error = "Session-server response body exceeds 1 MiB";
            response.body.clear();
            return response;
        }

        const std::size_t previousSize = response.body.size();
        response.body.resize(previousSize + static_cast<std::size_t>(available));
        DWORD bytesRead = 0U;
        if (!WinHttpReadData(
                request.get(),
                response.body.data() + previousSize,
                available,
                &bytesRead
            )) {
            response.transport_error = winHttpError("WinHttpReadData");
            response.body.clear();
            return response;
        }
        response.body.resize(previousSize + static_cast<std::size_t>(bytesRead));
        if (bytesRead == 0U) {
            break;
        }
    }
#else
    (void)url;
    response.transport_error = "WinHTTP is only available in the Windows BDS adapter";
#endif

    return response;
}

} // namespace native_java_gateway
