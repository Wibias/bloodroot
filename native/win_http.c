// native/win_http.c - loopback-only HTTP listener for the local Index API.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdint.h>
#include <string.h>

static volatile LONG bloodroot_wsa_started = 0;

static void bloodroot_http_init(void) {
    if (InterlockedCompareExchange(&bloodroot_wsa_started, 1, 0) == 0) {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
    }
}

int64_t bloodroot_http_listen(uint32_t port) {
    if (port == 0u || port > 65535u) return -1;
    bloodroot_http_init();
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return -1;
    BOOL reuse = TRUE;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((u_short)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr*)&addr, sizeof(addr)) != 0 || listen(s, 8) != 0) {
        closesocket(s);
        return -1;
    }
    return (int64_t)(uintptr_t)s;
}

int64_t bloodroot_http_accept(int64_t server, int32_t timeout_ms) {
    if (server <= 0) return 0;
    SOCKET s = (SOCKET)(uintptr_t)server;
    fd_set set;
    FD_ZERO(&set);
    FD_SET(s, &set);
    struct timeval tv;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    int ready = select(0, &set, NULL, NULL, &tv);
    if (ready <= 0) return 0;
    SOCKET c = accept(s, NULL, NULL);
    if (c == INVALID_SOCKET) return -1;
    DWORD timeout = 2000u;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, (const char*)&timeout, sizeof(timeout));
    return (int64_t)(uintptr_t)c;
}

int64_t bloodroot_http_recv(int64_t conn, uint8_t* out, size_t cap) {
    if (conn <= 0 || out == NULL || cap == 0u) return -1;
    int n = recv((SOCKET)(uintptr_t)conn, (char*)out, (int)(cap > 65536u ? 65536u : cap), 0);
    return (int64_t)n;
}

int64_t bloodroot_http_send(int64_t conn, const uint8_t* data, size_t len) {
    if (conn <= 0 || data == NULL) return -1;
    size_t sent = 0u;
    while (sent < len) {
        int n = send((SOCKET)(uintptr_t)conn, (const char*)(data + sent), (int)(len - sent), 0);
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return (int64_t)sent;
}

int32_t bloodroot_http_close(int64_t handle) {
    if (handle <= 0) return 0;
    return closesocket((SOCKET)(uintptr_t)handle) == 0 ? 0 : -1;
}

