#include "url_winhttp.h"

#include <stdlib.h>
#include <string.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>

enum { WAIT_RESOLVE_MS = 10000, WAIT_CONNECT_MS = 10000, WAIT_SEND_MS = 10000 };

static uint64_t now_ms(void *context)
{
    (void)context;
    return (uint64_t)GetTickCount64();
}

/* The text of an address is plain ASCII (url_parse checked it), so each byte is one wide character. */
static int widen(const char *text, wchar_t *out, size_t size)
{
    size_t i, length = strlen(text);

    if (length + 1 > size)
        return 0;
    for (i = 0; i <= length; i++)
        out[i] = (wchar_t)(unsigned char)text[i];
    return 1;
}

/* The header Location as plain ASCII, or an empty text when it is too long or not plain: a cut address could be
 * another address. */
static void read_location(HINTERNET request, char *out)
{
    wchar_t wide[URL_MAX + 2];
    DWORD size = (DWORD)sizeof wide;
    size_t i;

    out[0] = 0;
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, wide, &size, WINHTTP_NO_HEADER_INDEX))
        return;
    for (i = 0; wide[i] != 0; i++) {
        if (i >= URL_MAX || wide[i] < 0x21 || wide[i] > 0x7e)
            return;
        out[i] = (char)wide[i];
    }
    out[i] = 0;
}

static FetchError map_error(DWORD error)
{
    return error == ERROR_WINHTTP_TIMEOUT ? FETCH_ERR_TIMEOUT : FETCH_ERR_CONNECT;
}

/* 1 when the address is a public IPv4 or IPv6 address. */
static int address_public(const struct sockaddr *address)
{
    if (address == NULL)
        return 0;
    if (address->sa_family == AF_INET)
        return url_ip_public(URL_IPV4, (const unsigned char *)&((const struct sockaddr_in *)address)->sin_addr);
    if (address->sa_family == AF_INET6)
        return url_ip_public(URL_IPV6, ((const struct sockaddr_in6 *)address)->sin6_addr.s6_addr);
    return 0;
}

/* Say if the connection of a request that was sent goes to a public address. WinHTTP resolves the name by itself
 * when it connects, so a name that gave a public address to check_addresses can give another address to the
 * connection (DNS rebinding). The check here looks at the address that the connection really uses. A request
 * that was sent carries only the path: no cookie, no credentials. The answer is never read when this fails.
 * A player behind a private proxy fails this check too, and the files then come from the host of the game.
 * Return FETCH_OK, or FETCH_ERR_REQUEST when the address is not public or cannot be read. */
static FetchError check_connection(HINTERNET request)
{
    WINHTTP_CONNECTION_INFO info;
    DWORD size = sizeof info;

    memset(&info, 0, sizeof info);
    info.cbSize = sizeof info;
    if (!WinHttpQueryOption(request, WINHTTP_OPTION_CONNECTION_INFO, &info, &size))
        return FETCH_ERR_REQUEST;
    return address_public((const struct sockaddr *)&info.RemoteAddress) ? FETCH_OK : FETCH_ERR_REQUEST;
}

/* Resolve the name and say what it gives: FETCH_OK when every address is public, FETCH_ERR_REQUEST when one is
 * not (a name that points into the network of the player), FETCH_ERR_CONNECT when the name gives nothing.
 * This is the first check and it stops a request early. WinHTTP resolves the name again for the connection, so
 * check_connection looks at the address that the connection uses. The certificate check of the connection still
 * has to pass for the name. */
static FetchError check_addresses(const char *host)
{
    struct addrinfo hints, *list = NULL, *entry;
    WSADATA data;
    FetchError result = FETCH_OK;
    int any = 0;

    if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
        return FETCH_ERR_CONNECT;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, "443", &hints, &list) != 0 || list == NULL) {
        WSACleanup();
        return FETCH_ERR_CONNECT;
    }
    for (entry = list; entry != NULL && result == FETCH_OK; entry = entry->ai_next) {
        any = 1;
        if (!address_public(entry->ai_addr))
            result = FETCH_ERR_REQUEST;
    }
    freeaddrinfo(list);
    WSACleanup();
    return any ? result : FETCH_ERR_CONNECT;
}

static FetchError winhttp_get(void *context, const char *host, const char *path, size_t max_body, int64_t expected_size,
                              unsigned total_ms, int (*progress)(void *, size_t, size_t), void *progress_user, UrlReply *reply)
{
    wchar_t wide_host[URL_HOST_MAX + 1], wide_path[URL_MAX + 1];
    HINTERNET session = NULL, connection = NULL, request = NULL;
    FetchError result = FETCH_ERR_CONNECT;
    uint64_t deadline = now_ms(context) + (total_ms != 0 ? total_ms : FETCH_FILE_MS);
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, protocols, status = 0, status_size = sizeof status, features;
    DWORD length_value = 0, length_size = sizeof length_value;
    int have_length;
    unsigned char *body = NULL;
    size_t got = 0;

    if (!widen(host, wide_host, sizeof wide_host / sizeof wide_host[0]) || !widen(path, wide_path, sizeof wide_path / sizeof wide_path[0]))
        return FETCH_ERR_REQUEST;
    result = check_addresses(host);
    if (result != FETCH_OK)
        return result;
    result = FETCH_ERR_CONNECT;
    session = WinHttpOpen(L"OverRosa", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == NULL)
        return FETCH_ERR_CONNECT;
    WinHttpSetTimeouts(session, WAIT_RESOLVE_MS, WAIT_CONNECT_MS, WAIT_SEND_MS, FETCH_IDLE_MS);
    WinHttpSetOption(session, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof policy);
    protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof protocols);
    connection = WinHttpConnect(session, wide_host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (connection == NULL)
        goto done;
    request = WinHttpOpenRequest(connection, L"GET", wide_path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                 WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE);
    if (request == NULL)
        goto done;
    features = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION;
    WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &features, sizeof features);
    if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        result = map_error(GetLastError());
        goto done;
    }
    result = check_connection(request);
    if (result != FETCH_OK)
        goto done;
    result = FETCH_ERR_CONNECT;
    if (!WinHttpReceiveResponse(request, NULL)) {
        result = map_error(GetLastError());
        goto done;
    }
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                             WINHTTP_NO_HEADER_INDEX)) {
        result = FETCH_ERR_HEADER;
        goto done;
    }
    reply->status = (int)status;
    if (status != 200) {
        if (status >= 300 && status < 400)
            read_location(request, reply->location);
        result = FETCH_OK;
        goto done;
    }
    have_length = WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                      &length_value, &length_size, WINHTTP_NO_HEADER_INDEX);
    if (have_length && ((expected_size >= 0 && (int64_t)length_value != expected_size) || (size_t)length_value > max_body)) {
        result = FETCH_ERR_SIZE;
        goto done;
    }
    body = malloc(max_body + 2);
    if (body == NULL) {
        result = FETCH_ERR_MEMORY;
        goto done;
    }
    for (;;) {
        DWORD read = 0, want;

        if (now_ms(context) >= deadline) {
            result = FETCH_ERR_TIMEOUT;
            goto done;
        }
        if (progress != NULL && progress(progress_user, got, have_length ? (size_t)length_value : (size_t)(expected_size > 0 ? expected_size : 0))) {
            result = FETCH_ERR_CANCELED;
            goto done;
        }
        /* One byte more than the limit, so a body that is too long shows itself. */
        want = (DWORD)(max_body + 1 - got);
        if (want > 65536)
            want = 65536;
        if (want == 0) {
            result = FETCH_ERR_SIZE;
            goto done;
        }
        if (!WinHttpReadData(request, body + got, want, &read)) {
            result = map_error(GetLastError());
            goto done;
        }
        if (read == 0)
            break;
        got += read;
        if (got > max_body) {
            result = FETCH_ERR_SIZE;
            goto done;
        }
    }
    body[got] = 0;
    reply->body = body;
    reply->length = got;
    body = NULL;
    result = FETCH_OK;
done:
    free(body);
    if (request != NULL)
        WinHttpCloseHandle(request);
    if (connection != NULL)
        WinHttpCloseHandle(connection);
    if (session != NULL)
        WinHttpCloseHandle(session);
    return result;
}

const UrlIo *url_winhttp_io(void)
{
    static const UrlIo io = {NULL, winhttp_get, now_ms};

    return &io;
}
