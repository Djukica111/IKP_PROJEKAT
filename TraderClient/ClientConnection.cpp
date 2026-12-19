#include "ClientConnection.h"
#include "MessageIO.h"
#include "Serialization.h"

static const DWORD CLOSE_WAIT_MS = 1000;

static DWORD WINAPI receiverThread(LPVOID param) {
    const ClientConnection* c = static_cast<const ClientConnection*>(param);
    const SOCKET sock = c->sock; /* Client_Disconnect menja polje sock */
    MsgHeader header;
    uint8_t body[PROTOCOL_MAX_BODY_SIZE];
    while (recvMessage(sock, &header, body) == NET_OK) c->handler(&header, body, c->context);
    return 0;
}

bool Client_Connect(ClientConnection* c, const char* ip, unsigned short port, uint32_t traderId,
                    ClientMessageHandler handler, void* context) {
    c->receiver = 0;
    c->handler = handler;
    c->context = context;
    c->sock = connectToServer(ip, port);
    if (c->sock == INVALID_SOCKET) return false;
    setNoDelay(c->sock);

    c->receiver = CreateThread(0, 0, receiverThread, c, 0, 0);
    const LoginMsg login = { traderId };
    uint8_t body[BODY_SIZE_LOGIN];
    const int length = serializeLogin(&login, body);
    if (!c->receiver || sendMessage(c->sock, MSG_LOGIN, 0, body, static_cast<uint32_t>(length)) != NET_OK) {
        Client_Disconnect(c);
        return false;
    }
    return true;
}

void Client_Disconnect(ClientConnection* c) {
    if (c->sock != INVALID_SOCKET) {
        /* Server na kraj slanja zatvara vezu, pa se prijemna nit zavrsava sama. */
        shutdown(c->sock, SD_SEND);
        if (c->receiver) WaitForSingleObject(c->receiver, CLOSE_WAIT_MS);
        closeSocketSafe(&c->sock); /* prekida recv ako server nije odgovorio */
    }
    if (c->receiver) {
        WaitForSingleObject(c->receiver, INFINITE);
        CloseHandle(c->receiver);
        c->receiver = 0;
    }
}

bool Client_IsConnected(const ClientConnection* c) {
    return c->receiver && WaitForSingleObject(c->receiver, 0) == WAIT_TIMEOUT;
}
