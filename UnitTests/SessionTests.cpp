/*
 * NotifyRecorder.cpp vec definise Notify_* za testove trzista. Da bi se ovde testirala prava
 * implementacija, ona se ukljucuje pod drugim imenima.
 */
#define Notify_OfferAck      Real_OfferAck
#define Notify_TradeExec     Real_TradeExec
#define Notify_OfferExpired  Real_OfferExpired
#define Notify_Error         Real_Error
#define Notify_HourResultAll Real_HourResultAll
#include "../ExchangeServer/Notify.cpp"

#include "SessionTests.h"
#include "TestFramework.h"
#include <string.h>

static const unsigned short TEST_PORT = 27992;
static SOCKET g_listen = INVALID_SOCKET;

/* Povezuje klijenta i dodaje serversku stranu u tabelu. Vraca indeks sesije. */
static int connectSession(SOCKET* client) {
    *client = connectToServer("127.0.0.1", TEST_PORT);
    TEST_CHECK(*client != INVALID_SOCKET);
    SOCKET server = accept(g_listen, 0, 0);
    TEST_CHECK(server != INVALID_SOCKET);
    setRecvTimeout(*client, 2000);
    return Sessions_Add(server);
}

/* Radi isto sto i Notification Sender nit: salje dok ima poruka. Vraca broj slanja. */
static int sendPending() {
    static OutgoingData out;
    int count = 0;
    while (Sessions_TakeOutgoing(&out)) {
        const NetResult result = sendAll(out.sock, reinterpret_cast<const char*>(out.data), out.length);
        Sessions_FinishSend(out.sessionIndex, result == NET_OK);
        ++count;
    }
    return count;
}

/* Prima jednu poruku i proverava tip. */
static bool receive(SOCKET client, uint8_t type, MsgHeader* header, uint8_t* body) {
    return recvMessage(client, header, body) == NET_OK && header->msg_type == type;
}

static void testLogin() {
    SOCKET a, b, c;
    uint32_t trader = 0;
    const int first = connectSession(&a);
    const int second = connectSession(&b);
    TEST_CHECK(first >= 0 && second >= 0 && first != second);
    TEST_CHECK(Sessions_ActiveCount() == 2);
    TEST_CHECK(!Sessions_GetTrader(first, &trader));

    TEST_CHECK(Sessions_Login(first, 0) == ERR_INVALID_REQUEST);
    TEST_CHECK(Sessions_Login(first, 100) == ERR_NONE);
    TEST_CHECK(Sessions_GetTrader(first, &trader) && trader == 100);
    TEST_CHECK(Sessions_Login(first, 101) == ERR_ALREADY_LOGGED_IN);  /* drugi LOGIN iste sesije */
    TEST_CHECK(Sessions_Login(second, 100) == ERR_ALREADY_LOGGED_IN); /* trgovac vec povezan */
    TEST_CHECK(Sessions_Login(-1, 5) == ERR_INVALID_REQUEST);
    TEST_CHECK(Sessions_Login(MAX_SESSIONS, 5) == ERR_INVALID_REQUEST);

    /* Posle prekida isti trgovac moze odmah ponovo da se prijavi, i pre Reap. */
    Sessions_Disconnect(first);
    Sessions_Disconnect(first); /* ponovljen poziv je bezopasan */
    SOCKET ignored;
    TEST_CHECK(!Sessions_GetSocket(first, &ignored) && !Sessions_GetTrader(first, &trader));
    TEST_CHECK(Sessions_Login(second, 100) == ERR_NONE);

    Sessions_Reap();
    TEST_CHECK(Sessions_ActiveCount() == 1);
    TEST_CHECK(connectSession(&c) == first); /* oslobodjeno mesto se ponovo koristi */

    Sessions_Disconnect(first);
    Sessions_Disconnect(second);
    Sessions_Reap();
    TEST_CHECK(Sessions_ActiveCount() == 0);
    closeSocketSafe(&a);
    closeSocketSafe(&b);
    closeSocketSafe(&c);
}

static void testNotifyMessages() {
    SOCKET a, b, guest;
    MsgHeader header;
    uint8_t body[PROTOCOL_MAX_BODY_SIZE];
    const int first = connectSession(&a);
    const int second = connectSession(&b);
    const int third = connectSession(&guest); /* ne prijavljuje se */
    TEST_CHECK(Sessions_Login(first, 1) == ERR_NONE && Sessions_Login(second, 2) == ERR_NONE);

    OfferAckMsg ack = { 77, 5, OFFER_STATUS_ACTIVE, 123456 };
    TradeExecMsg trade = { 9, 77, 5, SIDE_SELL, 4800, 10000, 5000, 123456 };
    OfferExpiredMsg expired = { 77, 5, 5000 };
    HourResultMsg result = { 5, 10000, 4800 };
    Real_OfferAck(1, &ack);
    Real_TradeExec(1, &trade, true);
    Real_TradeExec(1, &trade, false);
    Real_OfferExpired(1, &expired);
    Real_Error(1, ERR_MARKET_CLOSED, 42);
    Real_HourResultAll(&result);
    Real_OfferAck(999, &ack); /* trgovac nije povezan: preskace se */
    TEST_CHECK(WaitForSingleObject(Sessions_OutboxEvent(), 0) == WAIT_OBJECT_0);
    TEST_CHECK(sendPending() == 2); /* 6 poruka za prvog i 1 za drugog, u po jednom slanju */

    OfferAckMsg ackIn = {};
    TEST_CHECK(receive(a, MSG_OFFER_ACK, &header, body));
    TEST_CHECK(deserializeOfferAck(body, header.payload_length, &ackIn));
    TEST_CHECK(ackIn.offer_id == 77 && ackIn.hour == 5 && ackIn.client_ts_us == 123456);

    TradeExecMsg tradeIn = {};
    TEST_CHECK(receive(a, MSG_TRADE_EXEC, &header, body) && header.flags == PROTOCOL_FLAG_IS_TAKER);
    TEST_CHECK(deserializeTradeExec(body, header.payload_length, &tradeIn));
    TEST_CHECK(tradeIn.tx_id == 9 && tradeIn.side == SIDE_SELL && tradeIn.remaining_qty_kwh == 5000);
    TEST_CHECK(receive(a, MSG_TRADE_EXEC, &header, body) && header.flags == 0);

    OfferExpiredMsg expiredIn = {};
    TEST_CHECK(receive(a, MSG_OFFER_EXPIRED, &header, body));
    TEST_CHECK(deserializeOfferExpired(body, header.payload_length, &expiredIn));
    TEST_CHECK(expiredIn.offer_id == 77 && expiredIn.unfulfilled_qty_kwh == 5000);

    ErrorMsg errorIn = {};
    TEST_CHECK(receive(a, MSG_ERROR, &header, body));
    TEST_CHECK(deserializeError(body, header.payload_length, &errorIn));
    TEST_CHECK(errorIn.error_code == ERR_MARKET_CLOSED && errorIn.ref_id == 42);

    HourResultMsg resultIn = {};
    TEST_CHECK(receive(a, MSG_HOUR_RESULT, &header, body));
    TEST_CHECK(receive(b, MSG_HOUR_RESULT, &header, body));
    TEST_CHECK(deserializeHourResult(body, header.payload_length, &resultIn));
    TEST_CHECK(resultIn.hour == 5 && resultIn.total_qty_kwh == 10000 && resultIn.avg_price_cents == 4800);

    /* Neprijavljen klijent ne dobija HOUR_RESULT, ali moze da dobije gresku preko sesije. */
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    ErrorMsg notLoggedIn = { ERR_NOT_LOGGED_IN, 0 };
    const int bodyLength = serializeError(&notLoggedIn, body);
    Sessions_SendToSession(third, frame, buildMessage(MSG_ERROR, 0, body, bodyLength, frame));
    TEST_CHECK(sendPending() == 1);
    TEST_CHECK(receive(guest, MSG_ERROR, &header, body));
    TEST_CHECK(deserializeError(body, header.payload_length, &errorIn) && errorIn.error_code == ERR_NOT_LOGGED_IN);

    Sessions_Disconnect(first);
    Sessions_Disconnect(second);
    Sessions_Disconnect(third);
    Sessions_Reap();
    closeSocketSafe(&a);
    closeSocketSafe(&b);
    closeSocketSafe(&guest);
}

/* Prekid veze dok je slanje u toku: soket ostaje otvoren sve do FinishSend. */
static void testDisconnectWhileSending() {
    static OutgoingData out;
    static OutgoingData other;
    SOCKET a;
    const int index = connectSession(&a);
    TEST_CHECK(Sessions_Login(index, 1) == ERR_NONE);
    const uint8_t data[4] = { 1, 2, 3, 4 };
    Sessions_SendToTrader(1, data, sizeof(data));
    TEST_CHECK(Sessions_TakeOutgoing(&out) && out.sessionIndex == index);

    Sessions_SendToTrader(1, data, sizeof(data));
    TEST_CHECK(!Sessions_TakeOutgoing(&other)); /* sesija je zauzeta */

    Sessions_Disconnect(index); /* brise i drugu poruku iz reda */
    Sessions_Reap();
    int type = 0;
    int size = sizeof(type);
    TEST_CHECK(getsockopt(out.sock, SOL_SOCKET, SO_TYPE, reinterpret_cast<char*>(&type), &size) == 0);

    const SOCKET old = out.sock;
    Sessions_FinishSend(index, false);
    Sessions_Reap();
    TEST_CHECK(getsockopt(old, SOL_SOCKET, SO_TYPE, reinterpret_cast<char*>(&type), &size) != 0);
    TEST_CHECK(!Sessions_TakeOutgoing(&other));
    closeSocketSafe(&a);
}

static void testTableFull() {
    /* Tabela ne koristi soket dok ga ne zatvori, pa su obicni nepovezani soketi dovoljni. */
    bool ok = true;
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        ok = ok && Sessions_Add(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)) == i;
    }
    TEST_CHECK(ok);
    SOCKET extra = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    TEST_CHECK(Sessions_Add(extra) == -1);
    closeSocketSafe(&extra);
    for (int i = 0; i < MAX_SESSIONS; ++i) Sessions_Disconnect(i);
    Sessions_Reap();
    TEST_CHECK(Sessions_ActiveCount() == 0);
}

static const int NOTIFY_THREADS = 4;
static const int MESSAGES_PER_THREAD = 5000;

/* offer_id nosi broj niti i redni broj, da se proveri redosled po niti. */
static DWORD WINAPI notifyThread(LPVOID param) {
    const uint64_t thread = reinterpret_cast<uintptr_t>(param);
    for (int i = 0; i < MESSAGES_PER_THREAD; ++i) {
        OfferAckMsg ack = { thread << 32 | static_cast<uint64_t>(i), 0, OFFER_STATUS_ACTIVE, 0 };
        Real_OfferAck(1 + i % 2, &ack);
    }
    return 0;
}

struct ReaderArgs {
    SOCKET sock;
    bool ok;
};

static DWORD WINAPI readerThread(LPVOID param) {
    ReaderArgs* args = static_cast<ReaderArgs*>(param);
    uint64_t last[NOTIFY_THREADS] = {};
    MsgHeader header;
    uint8_t body[PROTOCOL_MAX_BODY_SIZE];
    args->ok = true;
    for (int i = 0; i < NOTIFY_THREADS * MESSAGES_PER_THREAD / 2 && args->ok; ++i) {
        OfferAckMsg ack = {};
        args->ok = receive(args->sock, MSG_OFFER_ACK, &header, body) &&
            deserializeOfferAck(body, header.payload_length, &ack);
        if (!args->ok) break;
        const uint64_t thread = ack.offer_id >> 32;
        const uint64_t number = (ack.offer_id & 0xFFFFFFFF) + 1;
        args->ok = thread < NOTIFY_THREADS && number > last[thread];
        if (args->ok) last[thread] = number;
    }
    return 0;
}

static void testConcurrentNotify() {
    ReaderArgs readers[2];
    int sessions[2];
    HANDLE readerHandles[2];
    HANDLE writers[NOTIFY_THREADS];
    for (int i = 0; i < 2; ++i) {
        sessions[i] = connectSession(&readers[i].sock);
        TEST_CHECK(Sessions_Login(sessions[i], i + 1) == ERR_NONE);
        readerHandles[i] = CreateThread(0, 0, readerThread, &readers[i], 0, 0);
    }
    for (int i = 0; i < NOTIFY_THREADS; ++i) {
        writers[i] = CreateThread(0, 0, notifyThread, reinterpret_cast<LPVOID>(static_cast<uintptr_t>(i)), 0, 0);
    }

    /* Glavna nit je Sender: ceka na outboxEvent dok citaoci ne prime sve. */
    const ULONGLONG deadline = GetTickCount64() + 20000;
    while (WaitForMultipleObjects(2, readerHandles, TRUE, 0) == WAIT_TIMEOUT && GetTickCount64() < deadline) {
        WaitForSingleObject(Sessions_OutboxEvent(), 20);
        sendPending();
    }
    TEST_CHECK(WaitForMultipleObjects(NOTIFY_THREADS, writers, TRUE, 5000) == WAIT_OBJECT_0);
    TEST_CHECK(WaitForMultipleObjects(2, readerHandles, TRUE, 5000) == WAIT_OBJECT_0);
    for (int i = 0; i < NOTIFY_THREADS; ++i) CloseHandle(writers[i]);
    for (int i = 0; i < 2; ++i) {
        TEST_CHECK(readers[i].ok);
        CloseHandle(readerHandles[i]);
        Sessions_Disconnect(sessions[i]);
        closeSocketSafe(&readers[i].sock);
    }
    Sessions_Reap();
}

void runSessionTests() {
    TEST_CHECK(initWinsock());
    g_listen = createListenSocket(TEST_PORT, 8);
    TEST_CHECK(g_listen != INVALID_SOCKET);
    TEST_CHECK(Sessions_Init());

    TEST_SECTION("Sesije: prijava, prekid i ponovna prijava");
    testLogin();
    TEST_SECTION("Sesije: Notify_* poruke preko loopback-a");
    testNotifyMessages();
    TEST_SECTION("Sesije: prekid veze tokom slanja");
    testDisconnectWhileSending();
    TEST_SECTION("Sesije: puna tabela");
    testTableFull();
    TEST_SECTION("Sesije: 4 niti, 20.000 obavestenja, redosled po niti");
    testConcurrentNotify();

    /* Destroy zatvara i sesiju koja je ostala aktivna sa porukom u redu. */
    SOCKET a;
    TEST_CHECK(Sessions_Login(connectSession(&a), 1) == ERR_NONE);
    const uint8_t data[4] = { 1, 2, 3, 4 };
    Sessions_SendToTrader(1, data, sizeof(data));
    Sessions_Destroy();
    closeSocketSafe(&a);
    closeSocketSafe(&g_listen);
    cleanupWinsock();
}
