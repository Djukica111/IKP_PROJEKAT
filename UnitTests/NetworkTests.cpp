#include "NetworkTests.h"
#include "TestFramework.h"
#include "Network.h"
#include "Serialization.h"
#include "MessageIO.h"
#include "Domain.h"

/* Protocol.h i Domain.h moraju moci zajedno, a strane ponude se moraju poklapati
 * (server prepisuje side sa mreze direktno u Offer::side). */
static_assert(SIDE_BUY == OFFER_BUY && SIDE_SELL == OFFER_SELL, "WireSide != OfferSide");

/* Port za loopback test (mora biti slobodan na test masini). */
#define TEST_PORT 27991

/* ---------------- Primitivi i redosled bajtova ---------------- */

static void testPrimitives() {
    TEST_SECTION("Serijalizacija: primitivni tipovi (big-endian)");
    uint8_t b[16];
    int pos = 0;
    writeU16(b, &pos, 0x1234);
    writeU32(b, &pos, 0xA1B2C3D4u);
    writeU64(b, &pos, 0x0102030405060708ull);
    TEST_CHECK(pos == 14);
    TEST_CHECK(b[0] == 0x12 && b[1] == 0x34);
    TEST_CHECK(b[2] == 0xA1 && b[5] == 0xD4);
    TEST_CHECK(b[6] == 0x01 && b[13] == 0x08);

    pos = 0;
    TEST_CHECK(readU16(b, &pos) == 0x1234);
    TEST_CHECK(readU32(b, &pos) == 0xA1B2C3D4u);
    TEST_CHECK(readU64(b, &pos) == 0x0102030405060708ull);
    TEST_CHECK(pos == 14);

    uint64_t v = 0x1122334455667788ull;
    uint64_t n = hostToNet64(v);
    TEST_CHECK(((uint8_t*)&n)[0] == 0x11 && ((uint8_t*)&n)[7] == 0x88);
    TEST_CHECK(netToHost64(n) == v);
    TEST_CHECK(netToHost64(hostToNet64(0)) == 0);
    TEST_CHECK(netToHost64(hostToNet64(0xFFFFFFFFFFFFFFFFull)) == 0xFFFFFFFFFFFFFFFFull);
}

/* ---------------- Zaglavlje ---------------- */

static void testHeader() {
    TEST_SECTION("Serijalizacija: zaglavlje i validacija");
    uint8_t b[PROTOCOL_HEADER_SIZE];
    MsgHeader h = { BODY_SIZE_TRADE_EXEC, MSG_TRADE_EXEC, PROTOCOL_FLAG_IS_TAKER };
    TEST_CHECK(serializeHeader(&h, b) == PROTOCOL_HEADER_SIZE);
    TEST_CHECK(b[0] == 0 && b[1] == 0 && b[2] == 0 && b[3] == 50);
    TEST_CHECK(b[4] == MSG_TRADE_EXEC && b[5] == PROTOCOL_FLAG_IS_TAKER);

    MsgHeader r;
    deserializeHeader(b, &r);
    TEST_CHECK(r.payload_length == 50 && r.msg_type == MSG_TRADE_EXEC && r.flags == 1);
    TEST_CHECK(validateHeader(&r));

    /* Svaki poznat tip sa ispravnom duzinom je validan. */
    for (uint8_t t = MSG_LOGIN; t <= MSG_ERROR; t++) {
        MsgHeader x = { (uint32_t)protocolBodySize(t), t, 0 };
        TEST_CHECK(validateHeader(&x));
    }

    MsgHeader badLen = { 49, MSG_TRADE_EXEC, 0 };
    MsgHeader badType = { 4, 0x09, 0 };
    MsgHeader zeroType = { 4, 0x00, 0 };
    MsgHeader huge = { 0xFFFFFFFFu, MSG_LOGIN, 0 };
    TEST_CHECK(!validateHeader(&badLen));
    TEST_CHECK(!validateHeader(&badType));
    TEST_CHECK(!validateHeader(&zeroType));
    TEST_CHECK(!validateHeader(&huge));
}

/* ---------------- Round-trip svih 8 poruka ---------------- */

static void testMessageRoundTrips() {
    TEST_SECTION("Serijalizacija: round-trip svih 8 poruka");
    uint8_t b[PROTOCOL_MAX_BODY_SIZE];

    LoginMsg login = { 4000000001u }, login2 = { 0 };
    TEST_CHECK(serializeLogin(&login, b) == BODY_SIZE_LOGIN);
    TEST_CHECK(deserializeLogin(b, BODY_SIZE_LOGIN, &login2));
    TEST_CHECK(login2.trader_id == login.trader_id);
    TEST_CHECK(!deserializeLogin(b, BODY_SIZE_LOGIN - 1, &login2));

    SubmitOfferMsg so = { SIDE_SELL, 23, 12345ull, 250000ull, 0x00ABCDEF01234567ull }, so2 = {};
    TEST_CHECK(serializeSubmitOffer(&so, b) == BODY_SIZE_SUBMIT_OFFER);
    TEST_CHECK(b[0] == SIDE_SELL && b[1] == 23);
    TEST_CHECK(deserializeSubmitOffer(b, BODY_SIZE_SUBMIT_OFFER, &so2));
    TEST_CHECK(so2.side == so.side && so2.hour == so.hour && so2.price_cents == so.price_cents &&
               so2.qty_kwh == so.qty_kwh && so2.client_ts_us == so.client_ts_us);
    TEST_CHECK(!deserializeSubmitOffer(b, BODY_SIZE_SUBMIT_OFFER + 1, &so2));

    CancelOfferMsg co = { 7, 0xDEADBEEFCAFEBABEull }, co2 = {};
    TEST_CHECK(serializeCancelOffer(&co, b) == BODY_SIZE_CANCEL_OFFER);
    TEST_CHECK(deserializeCancelOffer(b, BODY_SIZE_CANCEL_OFFER, &co2));
    TEST_CHECK(co2.hour == 7 && co2.offer_id == co.offer_id);
    TEST_CHECK(!deserializeCancelOffer(b, 0, &co2));

    OfferAckMsg ack = { 99ull, 12, OFFER_STATUS_CANCELLED, 555ull }, ack2 = {};
    TEST_CHECK(serializeOfferAck(&ack, b) == BODY_SIZE_OFFER_ACK);
    TEST_CHECK(deserializeOfferAck(b, BODY_SIZE_OFFER_ACK, &ack2));
    TEST_CHECK(ack2.offer_id == 99 && ack2.hour == 12 && ack2.status == OFFER_STATUS_CANCELLED &&
               ack2.client_ts_us == 555);
    TEST_CHECK(!deserializeOfferAck(b, BODY_SIZE_OFFER_ACK - 1, &ack2));

    TradeExecMsg te = { 1ull, 2ull, 3, SIDE_BUY, 4ull, 5ull, 6ull, 0xFFFFFFFFFFFFFFFFull }, te2 = {};
    TEST_CHECK(serializeTradeExec(&te, b) == BODY_SIZE_TRADE_EXEC);
    TEST_CHECK(deserializeTradeExec(b, BODY_SIZE_TRADE_EXEC, &te2));
    TEST_CHECK(te2.tx_id == 1 && te2.offer_id == 2 && te2.hour == 3 && te2.side == SIDE_BUY &&
               te2.exec_price_cents == 4 && te2.exec_qty_kwh == 5 && te2.remaining_qty_kwh == 6 &&
               te2.client_ts_us == 0xFFFFFFFFFFFFFFFFull);
    TEST_CHECK(!deserializeTradeExec(b, BODY_SIZE_TRADE_EXEC - 1, &te2));

    HourResultMsg hr = { 0, 1000000ull, 8750ull }, hr2 = {};
    TEST_CHECK(serializeHourResult(&hr, b) == BODY_SIZE_HOUR_RESULT);
    TEST_CHECK(deserializeHourResult(b, BODY_SIZE_HOUR_RESULT, &hr2));
    TEST_CHECK(hr2.hour == 0 && hr2.total_qty_kwh == 1000000 && hr2.avg_price_cents == 8750);
    TEST_CHECK(!deserializeHourResult(b, BODY_SIZE_HOUR_RESULT + 1, &hr2));

    OfferExpiredMsg ex = { 42ull, 5, 1234ull }, ex2 = {};
    TEST_CHECK(serializeOfferExpired(&ex, b) == BODY_SIZE_OFFER_EXPIRED);
    TEST_CHECK(deserializeOfferExpired(b, BODY_SIZE_OFFER_EXPIRED, &ex2));
    TEST_CHECK(ex2.offer_id == 42 && ex2.hour == 5 && ex2.unfulfilled_qty_kwh == 1234);
    TEST_CHECK(!deserializeOfferExpired(b, BODY_SIZE_OFFER_EXPIRED - 1, &ex2));

    ErrorMsg er = { ERR_MARKET_CLOSED, 77ull }, er2 = {};
    TEST_CHECK(serializeError(&er, b) == BODY_SIZE_ERROR);
    TEST_CHECK(b[0] == 0 && b[1] == ERR_MARKET_CLOSED);
    TEST_CHECK(deserializeError(b, BODY_SIZE_ERROR, &er2));
    TEST_CHECK(er2.error_code == ERR_MARKET_CLOSED && er2.ref_id == 77);
    TEST_CHECK(!deserializeError(b, BODY_SIZE_ERROR + 1, &er2));
}

/* ---------------- Okvirovanje ---------------- */

static void testFraming() {
    TEST_SECTION("Okvirovanje: buildMessage / parseFrame");
    uint8_t body[PROTOCOL_MAX_BODY_SIZE];
    CancelOfferMsg co = { 3, 1000ull };
    int bodyLen = serializeCancelOffer(&co, body);

    /* Dve poruke jedna za drugom u istom baferu (kao sto TCP moze da ih isporuci). */
    uint8_t stream[2 * PROTOCOL_MAX_FRAME_SIZE];
    int len1 = buildMessage(MSG_CANCEL_OFFER, 0, body, (uint32_t)bodyLen, stream);
    TEST_CHECK(len1 == PROTOCOL_HEADER_SIZE + BODY_SIZE_CANCEL_OFFER);
    LoginMsg lg = { 5 };
    int lgLen = serializeLogin(&lg, body);
    int len2 = buildMessage(MSG_LOGIN, 0, body, (uint32_t)lgLen, stream + len1);
    int total = len1 + len2;

    MsgHeader h;
    int frameLen = 0;
    /* Svaka kraca duzina od prve poruke mora biti FRAME_INCOMPLETE. */
    bool allIncomplete = true;
    for (int i = 0; i < len1; i++) {
        if (parseFrame(stream, i, &h, &frameLen) != FRAME_INCOMPLETE) allIncomplete = false;
    }
    TEST_CHECK(allIncomplete);

    TEST_CHECK(parseFrame(stream, total, &h, &frameLen) == FRAME_OK);
    TEST_CHECK(frameLen == len1 && h.msg_type == MSG_CANCEL_OFFER);
    CancelOfferMsg co2 = {};
    TEST_CHECK(deserializeCancelOffer(stream + PROTOCOL_HEADER_SIZE, (int)h.payload_length, &co2));
    TEST_CHECK(co2.hour == 3 && co2.offer_id == 1000);

    TEST_CHECK(parseFrame(stream + len1, total - len1, &h, &frameLen) == FRAME_OK);
    TEST_CHECK(frameLen == len2 && h.msg_type == MSG_LOGIN);

    /* Neispravno zaglavlje (nepoznat tip) se odmah prepoznaje. */
    uint8_t bad[PROTOCOL_HEADER_SIZE] = { 0, 0, 0, 4, 0x7F, 0 };
    TEST_CHECK(parseFrame(bad, PROTOCOL_HEADER_SIZE, &h, &frameLen) == FRAME_INVALID);
    TEST_CHECK(sendMessage(INVALID_SOCKET, MSG_LOGIN, 0, body, PROTOCOL_MAX_BODY_SIZE + 1) == NET_BAD_MESSAGE);
}

/* ---------------- Loopback: sendMessage / recvMessage ---------------- */

static void testLoopback() {
    TEST_SECTION("Mreza: sendMessage / recvMessage preko loopback-a");
    SOCKET listenSock = createListenSocket(TEST_PORT, 1);
    TEST_CHECK(listenSock != INVALID_SOCKET);
    if (listenSock == INVALID_SOCKET) return;

    SOCKET client = connectToServer("127.0.0.1", TEST_PORT);
    SOCKET server = accept(listenSock, NULL, NULL);
    TEST_CHECK(client != INVALID_SOCKET && server != INVALID_SOCKET);
    TEST_CHECK(setSendTimeout(server, 500));
    TEST_CHECK(setRecvTimeout(client, 2000));
    TEST_CHECK(setNoDelay(client));
    TEST_CHECK(setKeepAlive(client, KEEP_ALIVE_IDLE_MS, KEEP_ALIVE_INTERVAL_MS));
    BOOL keepAlive = FALSE;
    int optionLength = sizeof(keepAlive);
    TEST_CHECK(getsockopt(client, SOL_SOCKET, SO_KEEPALIVE, reinterpret_cast<char*>(&keepAlive), &optionLength) == 0);
    TEST_CHECK(keepAlive);
    TEST_CHECK(!setKeepAlive(INVALID_SOCKET, KEEP_ALIVE_IDLE_MS, KEEP_ALIVE_INTERVAL_MS));

    uint8_t body[PROTOCOL_MAX_BODY_SIZE];
    uint8_t rbody[PROTOCOL_MAX_BODY_SIZE];
    MsgHeader h;

    /* Klijent -> server: SUBMIT_OFFER */
    SubmitOfferMsg so = { SIDE_BUY, 10, 9999ull, 500ull, 123456789ull }, so2 = {};
    int n = serializeSubmitOffer(&so, body);
    TEST_CHECK(sendMessage(client, MSG_SUBMIT_OFFER, 0, body, (uint32_t)n) == NET_OK);
    TEST_CHECK(recvMessage(server, &h, rbody) == NET_OK);
    TEST_CHECK(h.msg_type == MSG_SUBMIT_OFFER && h.payload_length == BODY_SIZE_SUBMIT_OFFER);
    TEST_CHECK(deserializeSubmitOffer(rbody, (int)h.payload_length, &so2));
    TEST_CHECK(so2.price_cents == 9999 && so2.client_ts_us == 123456789ull);

    /* Server -> klijent: TRADE_EXEC sa flegom is_taker */
    TradeExecMsg te = { 11ull, 22ull, 10, SIDE_BUY, 9999ull, 500ull, 0ull, 123456789ull }, te2 = {};
    n = serializeTradeExec(&te, body);
    TEST_CHECK(sendMessage(server, MSG_TRADE_EXEC, PROTOCOL_FLAG_IS_TAKER, body, (uint32_t)n) == NET_OK);
    TEST_CHECK(recvMessage(client, &h, rbody) == NET_OK);
    TEST_CHECK(h.msg_type == MSG_TRADE_EXEC && (h.flags & PROTOCOL_FLAG_IS_TAKER));
    TEST_CHECK(deserializeTradeExec(rbody, (int)h.payload_length, &te2));
    TEST_CHECK(te2.tx_id == 11 && te2.exec_qty_kwh == 500);

    /* Neispravno zaglavlje na mrezi -> NET_BAD_MESSAGE */
    uint8_t bad[PROTOCOL_HEADER_SIZE] = { 0, 0, 0, 99, MSG_LOGIN, 0 };
    TEST_CHECK(sendAll(client, (const char*)bad, PROTOCOL_HEADER_SIZE) == NET_OK);
    TEST_CHECK(recvMessage(server, &h, rbody) == NET_BAD_MESSAGE);

    /* Zatvaranje veze -> NET_CLOSED */
    closeSocketSafe(&client);
    TEST_CHECK(client == INVALID_SOCKET);
    TEST_CHECK(recvMessage(server, &h, rbody) == NET_CLOSED);

    closeSocketSafe(&server);
    closeSocketSafe(&listenSock);
}

void runNetworkTests() {
    testPrimitives();
    testHeader();
    testMessageRoundTrips();
    testFraming();

    if (initWinsock()) {
        testLoopback();
        cleanupWinsock();
    } else {
        TEST_CHECK(!"initWinsock nije uspeo");
    }
}
