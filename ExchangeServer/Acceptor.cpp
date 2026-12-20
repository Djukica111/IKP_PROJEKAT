/* Podrazumevanih 64 soketa nije dovoljno za MAX_SESSIONS; mora pre ukljucivanja winsock2.h. */
#define FD_SETSIZE 128
#include "Acceptor.h"
#include "MessageIO.h"
#include "ServerGlobals.h"
#include "Sessions.h"
#include <stdlib.h>
#include <string.h>

static_assert(MAX_SESSIONS + 1 <= FD_SETSIZE, "listen soket i sve sesije moraju da stanu u fd_set");

/* Primljeni bajtovi koji jos ne cine celu poruku. */
struct ReceiveBuffer {
    int length;
    uint8_t data[1024];
};

static_assert(sizeof(ReceiveBuffer::data) >= PROTOCOL_MAX_FRAME_SIZE, "cela poruka mora da stane u bafer");

static bool setNonBlocking(SOCKET sock, bool enabled) {
    u_long mode = enabled ? 1 : 0;
    return ioctlsocket(sock, FIONBIO, &mode) == 0;
}

/* Prihvata jednu konekciju, podesava soket i dodaje ga u tabelu sesija. */
static void acceptClient(SOCKET listenSocket, ReceiveBuffer* buffers) {
    SOCKET client = accept(listenSocket, 0, 0);
    if (client == INVALID_SOCKET) return; /* klijent je odustao pre accept-a */

    /* Prihvacen soket nasledjuje neblokirajuci rezim, a SO_SNDTIMEO vazi samo za blokirajuci. */
    const bool ready = setNonBlocking(client, false) &&
        setSendTimeout(client, CLIENT_SEND_TIMEOUT_MS) && setNoDelay(client) &&
        setKeepAlive(client, KEEP_ALIVE_IDLE_MS, KEEP_ALIVE_INTERVAL_MS);
    const int index = ready ? Sessions_Add(client) : -1;
    if (index < 0) {
        closeSocketSafe(&client);
        return;
    }
    buffers[index].length = 0;
}

/*
 * Cita ono sto je stiglo i obradjuje sve cele poruke; ostatak cuva za sledeci poziv.
 * Povratna vrednost: false ako vezu treba prekinuti.
 */
static bool receiveFrom(int index, SOCKET sock, ReceiveBuffer* buffer, const AcceptorArgs* args) {
    const int received = recv(sock, reinterpret_cast<char*>(buffer->data + buffer->length),
                              static_cast<int>(sizeof(buffer->data)) - buffer->length, 0);
    if (received <= 0) return false; /* 0 = klijent je zatvorio vezu */
    buffer->length += received;

    int offset = 0;
    while (true) {
        MsgHeader header;
        int frameLength = 0;
        const FrameStatus status = parseFrame(buffer->data + offset, buffer->length - offset, &header, &frameLength);
        if (status == FRAME_INVALID) return false;
        if (status == FRAME_INCOMPLETE) break;
        if (!args->handler(index, &header, buffer->data + offset + PROTOCOL_HEADER_SIZE, args->context)) return false;
        offset += frameLength;
    }
    /* Ostatak je kraci od jedne poruke, pa u baferu uvek ima mesta za sledeci recv. */
    buffer->length -= offset;
    if (offset > 0 && buffer->length > 0) memmove(buffer->data, buffer->data + offset, buffer->length);
    return true;
}

DWORD WINAPI AcceptorThread(LPVOID param) {
    const AcceptorArgs* args = static_cast<const AcceptorArgs*>(param);
    ReceiveBuffer* buffers = static_cast<ReceiveBuffer*>(calloc(MAX_SESSIONS, sizeof(ReceiveBuffer)));
    /* Neblokirajuci listen soket: accept ne sme da stane ako klijent odustane posle select-a. */
    if (!buffers || !setNonBlocking(args->listenSocket, true)) {
        free(buffers);
        return 1;
    }

    while (WaitForSingleObject(g_shutdownEvent, 0) == WAIT_TIMEOUT) {
        Sessions_Reap();

        fd_set readable;
        SOCKET sockets[MAX_SESSIONS];
        FD_ZERO(&readable);
        FD_SET(args->listenSocket, &readable);
        for (int i = 0; i < MAX_SESSIONS; ++i) {
            sockets[i] = INVALID_SOCKET;
            if (Sessions_GetSocket(i, &sockets[i])) FD_SET(sockets[i], &readable);
        }

        timeval timeout = { 0, ACCEPTOR_SELECT_TIMEOUT_MS * 1000 };
        const int ready = select(0, &readable, 0, 0, &timeout);
        if (ready == SOCKET_ERROR) {
            WaitForSingleObject(g_shutdownEvent, ACCEPTOR_SELECT_TIMEOUT_MS); /* bez praznog vrcenja */
            continue;
        }
        if (ready == 0) continue;

        for (int i = 0; i < MAX_SESSIONS; ++i) {
            if (sockets[i] == INVALID_SOCKET || !FD_ISSET(sockets[i], &readable)) continue;
            if (!receiveFrom(i, sockets[i], &buffers[i], args)) Sessions_Disconnect(i);
        }
        if (FD_ISSET(args->listenSocket, &readable)) acceptClient(args->listenSocket, buffers);
    }

    free(buffers);
    return 0;
}
