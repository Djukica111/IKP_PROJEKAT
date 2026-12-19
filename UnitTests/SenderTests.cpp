#include "SenderTests.h"
#include "TestFramework.h"
#include "MessageIO.h"
#include "RingBuffer.h"
#include "Serialization.h"
#include "../ExchangeServer/Acceptor.h"
#include "../ExchangeServer/Market.h"
#include "../ExchangeServer/Sender.h"
#include "../ExchangeServer/ServerGlobals.h"
#include "../ExchangeServer/Sessions.h"

static const unsigned short TEST_PORT = 27994;

/* Acceptor i Sender nit sa praznim handler-om: ovi testovi proveravaju samo slanje. */
struct NetworkServer {
    AcceptorArgs args;
    HANDLE threads[2];
};

static bool ignoreMessage(int, const MsgHeader*, const uint8_t*, void*) { return true; }

static void startServer(NetworkServer* s) {
    TEST_CHECK(Sessions_Init());
    g_shutdownEvent = CreateEventW(0, TRUE, FALSE, 0);
    s->args.listenSocket = createListenSocket(TEST_PORT, SOMAXCONN);
    s->args.handler = ignoreMessage;
    s->args.context = 0;
    TEST_CHECK(g_shutdownEvent != 0 && s->args.listenSocket != INVALID_SOCKET);
    s->threads[0] = CreateThread(0, 0, AcceptorThread, &s->args, 0, 0);
    s->threads[1] = CreateThread(0, 0, SenderThread, 0, 0, 0);
    TEST_CHECK(s->threads[0] != 0 && s->threads[1] != 0);
}

static void stopServer(NetworkServer* s) {
    SetEvent(g_shutdownEvent);
    TEST_CHECK(WaitForMultipleObjects(2, s->threads, TRUE, 2000) == WAIT_OBJECT_0);
    CloseHandle(s->threads[0]);
    CloseHandle(s->threads[1]);
    closeSocketSafe(&s->args.listenSocket);
    Sessions_Destroy();
    CloseHandle(g_shutdownEvent);
    g_shutdownEvent = 0;
}

static bool waitForSessions(int count) {
    for (int i = 0; i < 1000 && Sessions_ActiveCount() != count; ++i) Sleep(5);
    return Sessions_ActiveCount() == count;
}

/* Povezuje klijenta i prijavljuje ga kao trgovca. Sesije se popunjavaju redom od indeksa 0. */
static SOCKET connectTrader(int session, uint32_t trader) {
    SOCKET sock = connectToServer("127.0.0.1", TEST_PORT);
    TEST_CHECK(sock != INVALID_SOCKET);
    setRecvTimeout(sock, 3000);
    TEST_CHECK(waitForSessions(session + 1));
    TEST_CHECK(Sessions_Login(session, trader) == ERR_NONE);
    return sock;
}

static int makeExpired(uint64_t offerId, uint8_t* frame) {
    const OfferExpiredMsg message = { offerId, 3, 10 };
    uint8_t body[BODY_SIZE_OFFER_EXPIRED];
    const int length = serializeOfferExpired(&message, body);
    return buildMessage(MSG_OFFER_EXPIRED, 0, body, static_cast<uint32_t>(length), frame);
}

static void queueMessage(uint32_t trader, uint64_t offerId) {
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    const int length = makeExpired(offerId, frame);
    Sessions_SendToTrader(trader, frame, length);
}

/* Prima jednu poruku i proverava njen offer_id. */
static bool expectMessage(SOCKET sock, uint64_t offerId) {
    MsgHeader header;
    uint8_t body[PROTOCOL_MAX_BODY_SIZE];
    OfferExpiredMsg message = {};
    return recvMessage(sock, &header, body) == NET_OK && header.msg_type == MSG_OFFER_EXPIRED &&
        deserializeOfferExpired(body, static_cast<int>(header.payload_length), &message) &&
        message.offer_id == offerId;
}

static void testDelivery() {
    NetworkServer server;
    startServer(&server);
    SOCKET a = connectTrader(0, 1);
    SOCKET b = connectTrader(1, 2);

    /* Poruka po poruka: svaki signal mora da probudi nit. */
    bool ok = true;
    for (uint64_t i = 1; i <= 200 && ok; ++i) {
        queueMessage(1, i);
        ok = expectMessage(a, i);
    }
    TEST_CHECK(ok);

    /* Mnogo poruka odjednom, naizmenicno za dva trgovca: svaki dobija samo svoje, po redu. */
    for (uint64_t i = 1; i <= 5000; ++i) queueMessage(1 + i % 2, i);
    for (uint64_t i = 1; i <= 5000 && ok; ++i) ok = expectMessage(i % 2 ? b : a, i);
    TEST_CHECK(ok);

    /* Svima. */
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    const int length = makeExpired(77, frame);
    Sessions_Broadcast(frame, length);
    TEST_CHECK(expectMessage(a, 77) && expectMessage(b, 77));

    stopServer(&server);
    closeSocketSafe(&a);
    closeSocketSafe(&b);
}

/*
 * Klijent koji ne cita puni TCP bafere, pa send staje. Posle SO_SNDTIMEO gubi vezu samo on,
 * a ostali trgovci dobijaju sve poruke.
 */
static void testSlowClient() {
    const int FLOOD = 200000; /* oko 4,6 MB, vise nego sto staje u TCP bafere */
    NetworkServer server;
    startServer(&server);
    SOCKET slow = connectTrader(0, 1);
    SOCKET fast = connectTrader(1, 2);
    const int small = 4096;
    setsockopt(slow, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&small), sizeof(small));

    for (int i = 1; i <= FLOOD; ++i) queueMessage(1, i);
    const ULONGLONG start = GetTickCount64();
    bool ok = true;
    ULONGLONG longest = 0;
    for (uint64_t i = 1; GetTickCount64() - start < 2000 && ok; ++i) {
        const ULONGLONG sent = GetTickCount64();
        queueMessage(2, i);
        ok = expectMessage(fast, i);
        if (GetTickCount64() - sent > longest) longest = GetTickCount64() - sent;
    }
    TEST_CHECK(ok);
    printf("   najduze cekanje brzog klijenta: %llu ms\n", longest);
    TEST_CHECK(longest < 2 * CLIENT_SEND_TIMEOUT_MS);
    TEST_CHECK(waitForSessions(1)); /* spor klijent je iskljucen */
    uint32_t trader = 0;
    TEST_CHECK(!Sessions_GetTrader(0, &trader) && Sessions_GetTrader(1, &trader) && trader == 2);

    stopServer(&server);
    closeSocketSafe(&slow);
    closeSocketSafe(&fast);
}

/* Klijent nestaje dok mu server salje; trgovac posle toga moze ponovo da se prijavi. */
static void testClientDisappears() {
    NetworkServer server;
    startServer(&server);
    SOCKET gone = connectTrader(0, 1);
    for (int i = 1; i <= 20000; ++i) queueMessage(1, i);
    const linger reset = { 1, 0 };
    setsockopt(gone, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&reset), sizeof(reset));
    closesocket(gone);
    TEST_CHECK(waitForSessions(0));
    queueMessage(1, 1); /* trgovac nije povezan: preskace se */

    SOCKET sock = connectToServer("127.0.0.1", TEST_PORT);
    setRecvTimeout(sock, 3000);
    TEST_CHECK(waitForSessions(1));
    int session = 0;
    SOCKET ignored;
    while (session < MAX_SESSIONS && !Sessions_GetSocket(session, &ignored)) ++session;
    TEST_CHECK(Sessions_Login(session, 1) == ERR_NONE);
    queueMessage(1, 42);
    TEST_CHECK(expectMessage(sock, 42)); /* stare poruke su obrisane */
    stopServer(&server);
    closeSocketSafe(&sock);
}

/* Sve vrste niti servera se zavrsavaju same, i dok Sender stoji na sporom klijentu. */
static void testShutdownUnderLoad() {
    DWORD handlesBefore = 0;
    for (int round = 0; round < 3; ++round) {
        NetworkServer server;
        RingBuffer requests;
        const MarketConfig config = { 3600000, 3600000 };
        startServer(&server);
        TEST_CHECK(Market_InitAll(&config));
        TEST_CHECK(RingBuffer_Init(&requests, 16, g_shutdownEvent));
        HANDLE threads[3] = {
            CreateThread(0, 0, WorkerThread, &requests, 0, 0),
            CreateThread(0, 0, WorkerThread, &requests, 0, 0),
            CreateThread(0, 0, MarketCloserThread, 0, 0, 0)
        };
        SOCKET client = connectTrader(0, 1);
        for (int i = 1; i <= 100000; ++i) queueMessage(1, i); /* klijent nista ne cita */

        SetEvent(g_shutdownEvent);
        TEST_CHECK(WaitForMultipleObjects(3, threads, TRUE, 2000) == WAIT_OBJECT_0);
        for (int i = 0; i < 3; ++i) CloseHandle(threads[i]);
        RingBuffer_Destroy(&requests);
        Market_DestroyAll();
        stopServer(&server);
        closeSocketSafe(&client);

        /* Prva runda zagreva WinSock; posle nje broj handle-ova ne sme da raste. */
        DWORD handles = 0;
        TEST_CHECK(GetProcessHandleCount(GetCurrentProcess(), &handles));
        if (round == 0) handlesBefore = handles;
        else TEST_CHECK(handles <= handlesBefore);
    }
}

void runSenderTests() {
    TEST_CHECK(initWinsock());
    TEST_SECTION("Sender: isporuka, redosled i slanje svima");
    testDelivery();
    TEST_SECTION("Sender: spor klijent ne zaustavlja ostale");
    testSlowClient();
    TEST_SECTION("Sender: klijent nestaje tokom slanja");
    testClientDisappears();
    TEST_SECTION("Uredno gasenje: sve niti, bez curenja handle-ova");
    testShutdownUnderLoad();
    cleanupWinsock();
}
