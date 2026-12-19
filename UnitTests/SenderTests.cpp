#include "SenderTests.h"
#include "TestFramework.h"
#include "MessageIO.h"
#include "Serialization.h"
#include "../ExchangeServer/Acceptor.h"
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

void runSenderTests() {
    TEST_CHECK(initWinsock());
    TEST_SECTION("Sender: isporuka, redosled i slanje svima");
    testDelivery();
    cleanupWinsock();
}
