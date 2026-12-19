#include "AcceptorTests.h"
#include "TestFramework.h"
#include "MessageIO.h"
#include "Serialization.h"
#include "../ExchangeServer/Acceptor.h"
#include "../ExchangeServer/ServerGlobals.h"
#include "../ExchangeServer/Sessions.h"

static const unsigned short TEST_PORT = 27993;
static const int CLIENTS = 50;

/* Sabira offer_id primljenih CANCEL poruka; offer_id 666 trazi prekid veze. */
static volatile LONG g_messages;
static volatile LONGLONG g_idSum;

static bool countingHandler(int, const MsgHeader* header, const uint8_t* body, void* context) {
    CancelOfferMsg message = {};
    if (context != &g_messages) return false;
    if (!deserializeCancelOffer(body, static_cast<int>(header->payload_length), &message)) return false;
    if (message.offer_id == 666) return false;
    InterlockedExchangeAdd64(&g_idSum, static_cast<LONGLONG>(message.offer_id));
    InterlockedIncrement(&g_messages);
    return true;
}

static int makeFrame(uint64_t offerId, uint8_t* frame) {
    const CancelOfferMsg message = { 1, offerId };
    uint8_t body[BODY_SIZE_CANCEL_OFFER];
    const int length = serializeCancelOffer(&message, body);
    return buildMessage(MSG_CANCEL_OFFER, 0, body, static_cast<uint32_t>(length), frame);
}

static bool sendBytes(SOCKET sock, const uint8_t* data, int length) {
    return sendAll(sock, reinterpret_cast<const char*>(data), length) == NET_OK;
}

static bool waitForMessages(LONG count) {
    for (int i = 0; i < 400 && g_messages < count; ++i) Sleep(5);
    return g_messages == count;
}

static bool waitForSessions(int count) {
    for (int i = 0; i < 400 && Sessions_ActiveCount() != count; ++i) Sleep(5);
    return Sessions_ActiveCount() == count;
}

static SOCKET connectClient() {
    SOCKET sock = connectToServer("127.0.0.1", TEST_PORT);
    TEST_CHECK(sock != INVALID_SOCKET);
    setRecvTimeout(sock, 2000);
    return sock;
}

/* true ako je server prekinuo vezu. */
static bool isClosedByServer(SOCKET sock) {
    char byte;
    const NetResult result = recvAll(sock, &byte, 1);
    return result == NET_CLOSED || result == NET_ERROR;
}

static void testFraming() {
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    uint8_t stream[PROTOCOL_MAX_FRAME_SIZE * 200];
    SOCKET slow = connectClient();
    SOCKET fast = connectClient();
    TEST_CHECK(waitForSessions(2));
    g_messages = 0;
    g_idSum = 0;

    /* Prvi klijent staje na pola poruke; drugi za to vreme radi normalno. */
    const int length = makeFrame(10, frame);
    TEST_CHECK(sendBytes(slow, frame, length / 2));
    int total = 0;
    for (int i = 0; i < 200; ++i) total += makeFrame(1, stream + total);
    TEST_CHECK(sendBytes(fast, stream, total)); /* 200 spojenih poruka, vise od prijemnog bafera */
    TEST_CHECK(waitForMessages(200) && g_idSum == 200);
    TEST_CHECK(sendBytes(slow, frame + length / 2, length - length / 2));
    TEST_CHECK(waitForMessages(201) && g_idSum == 210);

    /* Bajt po bajt. */
    for (int i = 0; i < length; ++i) {
        TEST_CHECK(sendBytes(slow, frame + i, 1));
        Sleep(2);
    }
    TEST_CHECK(waitForMessages(202) && g_idSum == 220);

    closeSocketSafe(&slow);
    closeSocketSafe(&fast);
    TEST_CHECK(waitForSessions(0));
}

static void testDisconnects() {
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    const int length = makeFrame(1, frame);
    SOCKET good = connectClient();
    g_messages = 0;

    /* Nepoznat tip poruke. */
    SOCKET bad = connectClient();
    TEST_CHECK(waitForSessions(2));
    frame[4] = 0x7F;
    TEST_CHECK(sendBytes(bad, frame, length));
    TEST_CHECK(isClosedByServer(bad));
    closeSocketSafe(&bad);

    /* Duzina ne odgovara tipu: server ne sme da ceka 4 GB. */
    makeFrame(1, frame);
    frame[0] = 0xFF;
    bad = connectClient();
    TEST_CHECK(sendBytes(bad, frame, length));
    TEST_CHECK(isClosedByServer(bad));
    closeSocketSafe(&bad);

    /* Handler trazi prekid; poruka iza toga se ne obradjuje. */
    uint8_t two[PROTOCOL_MAX_FRAME_SIZE * 2];
    int total = makeFrame(666, two);
    total += makeFrame(1, two + total);
    bad = connectClient();
    TEST_CHECK(sendBytes(bad, two, total));
    TEST_CHECK(isClosedByServer(bad));
    closeSocketSafe(&bad);

    /* Nagli prekid (RST) usred poruke. */
    makeFrame(1, frame);
    bad = connectClient();
    TEST_CHECK(waitForSessions(2));
    TEST_CHECK(sendBytes(bad, frame, 3));
    const linger reset = { 1, 0 };
    setsockopt(bad, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&reset), sizeof(reset));
    closesocket(bad);
    TEST_CHECK(waitForSessions(1));

    /* Ostatak prethodnog klijenta ne sme da ostane u baferu novog na istom mestu. */
    bad = connectClient();
    TEST_CHECK(waitForSessions(2));
    TEST_CHECK(g_messages == 0);
    TEST_CHECK(sendBytes(bad, frame, length) && sendBytes(good, frame, length));
    TEST_CHECK(waitForMessages(2));
    closeSocketSafe(&bad);
    closeSocketSafe(&good);
    TEST_CHECK(waitForSessions(0));
}

static void testTableFull() {
    static SOCKET clients[MAX_SESSIONS];
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    for (int i = 0; i < MAX_SESSIONS; ++i) clients[i] = connectClient();
    TEST_CHECK(waitForSessions(MAX_SESSIONS));
    SOCKET extra = connectClient();
    TEST_CHECK(isClosedByServer(extra));
    closeSocketSafe(&extra);

    /* I poslednja sesija radi, pa je FD_SETSIZE dovoljno velik. */
    g_messages = 0;
    const int length = makeFrame(1, frame);
    for (int i = 0; i < MAX_SESSIONS; ++i) TEST_CHECK(sendBytes(clients[i], frame, length));
    TEST_CHECK(waitForMessages(MAX_SESSIONS));
    for (int i = 0; i < MAX_SESSIONS; ++i) closeSocketSafe(&clients[i]);
    TEST_CHECK(waitForSessions(0));
}

static DWORD WINAPI clientThread(LPVOID) {
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    SOCKET sock = connectToServer("127.0.0.1", TEST_PORT);
    if (sock == INVALID_SOCKET) return 1;
    bool ok = true;
    for (int i = 1; i <= 200 && ok; ++i) ok = sendBytes(sock, frame, makeFrame(i, frame));
    closeSocketSafe(&sock);
    return ok ? 0 : 1;
}

static void testManyClients() {
    HANDLE threads[CLIENTS];
    g_messages = 0;
    g_idSum = 0;
    for (int i = 0; i < CLIENTS; ++i) {
        threads[i] = CreateThread(0, 0, clientThread, 0, 0, 0);
        TEST_CHECK(threads[i] != 0);
    }
    TEST_CHECK(WaitForMultipleObjects(CLIENTS, threads, TRUE, 20000) == WAIT_OBJECT_0);
    for (int i = 0; i < CLIENTS; ++i) {
        DWORD code = 1;
        TEST_CHECK(GetExitCodeThread(threads[i], &code) && code == 0);
        CloseHandle(threads[i]);
    }
    TEST_CHECK(waitForMessages(CLIENTS * 200));
    TEST_CHECK(g_idSum == CLIENTS * (200 * 201 / 2));
    TEST_CHECK(waitForSessions(0));
}

void runAcceptorTests() {
    TEST_CHECK(initWinsock());
    TEST_CHECK(Sessions_Init());
    g_shutdownEvent = CreateEventW(0, TRUE, FALSE, 0);
    AcceptorArgs args = { createListenSocket(TEST_PORT, SOMAXCONN), countingHandler, const_cast<LONG*>(&g_messages) };
    TEST_CHECK(g_shutdownEvent != 0 && args.listenSocket != INVALID_SOCKET);
    HANDLE thread = CreateThread(0, 0, AcceptorThread, &args, 0, 0);
    TEST_CHECK(thread != 0);

    TEST_SECTION("Acceptor: delimicne i spojene poruke");
    testFraming();
    TEST_SECTION("Acceptor: neispravno zaglavlje i prekid veze");
    testDisconnects();
    TEST_SECTION("Acceptor: puna tabela, 127 klijenata");
    testTableFull();
    TEST_SECTION("Acceptor: 50 klijenata, 10.000 poruka");
    testManyClients();

    TEST_SECTION("Acceptor: zavrsetak niti pri gasenju");
    SOCKET connected = connectClient();
    TEST_CHECK(waitForSessions(1));
    SetEvent(g_shutdownEvent);
    TEST_CHECK(WaitForSingleObject(thread, 1000) == WAIT_OBJECT_0);
    CloseHandle(thread);
    closeSocketSafe(&args.listenSocket);
    Sessions_Destroy();
    closeSocketSafe(&connected);
    CloseHandle(g_shutdownEvent);
    g_shutdownEvent = 0;
    cleanupWinsock();
}
