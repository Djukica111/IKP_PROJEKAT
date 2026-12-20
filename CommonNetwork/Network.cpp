#include "Network.h"
#include <mstcpip.h>

/* Pretvara WinSock gresku poslednje operacije u NetResult. */
static NetResult lastErrorToResult() {
    int err = WSAGetLastError();
    if (err == WSAETIMEDOUT) {
        return NET_TIMEOUT;
    }
    return NET_ERROR;
}

bool initWinsock() {
    WSADATA wsa;
    return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
}

void cleanupWinsock() {
    WSACleanup();
}

NetResult sendAll(SOCKET sock, const char* buf, int len) {
    int sent = 0;
    while (sent < len) {
        int n = send(sock, buf + sent, len - sent, 0);
        if (n == SOCKET_ERROR) {
            return lastErrorToResult();
        }
        sent += n;
    }
    return NET_OK;
}

NetResult recvAll(SOCKET sock, char* buf, int len) {
    int received = 0;
    while (received < len) {
        int n = recv(sock, buf + received, len - received, 0);
        if (n == 0) {
            return NET_CLOSED;
        }
        if (n == SOCKET_ERROR) {
            return lastErrorToResult();
        }
        received += n;
    }
    return NET_OK;
}

SOCKET createListenSocket(unsigned short port, int backlog) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        return INVALID_SOCKET;
    }

    BOOL exclusive = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&exclusive, sizeof(exclusive));

    sockaddr_in addr;
    ZeroMemory(&addr, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);

    if (bind(s, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR ||
        listen(s, backlog) == SOCKET_ERROR) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

SOCKET connectToServer(const char* ip, unsigned short port) {
    sockaddr_in addr;
    ZeroMemory(&addr, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
        return INVALID_SOCKET;
    }

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        return INVALID_SOCKET;
    }
    if (connect(s, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

bool setSendTimeout(SOCKET sock, DWORD timeoutMs) {
    return setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO,
                      (const char*)&timeoutMs, sizeof(timeoutMs)) == 0;
}

bool setRecvTimeout(SOCKET sock, DWORD timeoutMs) {
    return setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO,
                      (const char*)&timeoutMs, sizeof(timeoutMs)) == 0;
}

bool setNoDelay(SOCKET sock) {
    BOOL on = TRUE;
    return setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, (const char*)&on, sizeof(on)) == 0;
}

bool setKeepAlive(SOCKET sock, DWORD idleMs, DWORD intervalMs) {
    tcp_keepalive options = { 1, idleMs, intervalMs };
    DWORD returned = 0;
    return WSAIoctl(sock, SIO_KEEPALIVE_VALS, &options, sizeof(options), NULL, 0, &returned, NULL, NULL) == 0;
}

void closeSocketSafe(SOCKET* sock) {
    if (sock == NULL || *sock == INVALID_SOCKET) {
        return;
    }
    shutdown(*sock, SD_BOTH);
    closesocket(*sock);
    *sock = INVALID_SOCKET;
}
