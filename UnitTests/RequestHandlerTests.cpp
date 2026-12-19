#include "RequestHandlerTests.h"
#include "TestFramework.h"
#include "MessageIO.h"
#include "RingBuffer.h"
#include "Serialization.h"
#include "../ExchangeServer/RequestHandler.h"
#include "../ExchangeServer/Sessions.h"

static RingBuffer g_requests;

/* Prosledjuje telo poruke direktno handler-u, kao sto to radi Acceptor nit. */
static bool process(int session, uint8_t type, const uint8_t* body, int length) {
    const MsgHeader header = { static_cast<uint32_t>(length), type, 0 };
    return RequestHandler_Process(session, &header, body, &g_requests);
}

static bool login(int session, uint32_t trader) {
    const LoginMsg message = { trader };
    uint8_t body[BODY_SIZE_LOGIN];
    return process(session, MSG_LOGIN, body, serializeLogin(&message, body));
}

static bool submit(int session, uint64_t timestamp) {
    const SubmitOfferMsg message = { SIDE_SELL, 13, 4800, 15000, timestamp };
    uint8_t body[BODY_SIZE_SUBMIT_OFFER];
    return process(session, MSG_SUBMIT_OFFER, body, serializeSubmitOffer(&message, body));
}

static bool cancel(int session, uint64_t offerId) {
    const CancelOfferMsg message = { 13, offerId };
    uint8_t body[BODY_SIZE_CANCEL_OFFER];
    return process(session, MSG_CANCEL_OFFER, body, serializeCancelOffer(&message, body));
}

/* Uzima jednu poruku iz reda sesije i proverava da li je to ocekivana greska. */
static void checkError(int session, uint16_t code, uint64_t refId) {
    static OutgoingData out;
    MsgHeader header = {};
    ErrorMsg error = {};
    int length = 0;
    TEST_CHECK(Sessions_TakeOutgoing(&out) && out.sessionIndex == session);
    TEST_CHECK(parseFrame(out.data, out.length, &header, &length) == FRAME_OK && length == out.length);
    TEST_CHECK(header.msg_type == MSG_ERROR);
    TEST_CHECK(deserializeError(out.data + PROTOCOL_HEADER_SIZE, BODY_SIZE_ERROR, &error));
    TEST_CHECK(error.error_code == code && error.ref_id == refId);
    Sessions_FinishSend(session, true);
}

static bool nothingToSend() {
    static OutgoingData out;
    return !Sessions_TakeOutgoing(&out);
}

static void testLogin(int first, int second) {
    /* Pre prijave zahtevi ne ulaze u bafer. */
    TEST_CHECK(submit(first, 777));
    checkError(first, ERR_NOT_LOGGED_IN, 777);
    TEST_CHECK(cancel(first, 55));
    checkError(first, ERR_NOT_LOGGED_IN, 55);
    TEST_CHECK(RingBuffer_Count(&g_requests) == 0);

    TEST_CHECK(login(first, 0));
    checkError(first, ERR_INVALID_REQUEST, 0);
    TEST_CHECK(login(first, 100) && nothingToSend()); /* uspeh se ne potvrdjuje */
    TEST_CHECK(login(first, 100));
    checkError(first, ERR_ALREADY_LOGGED_IN, 0);
    TEST_CHECK(login(second, 100));
    checkError(second, ERR_ALREADY_LOGGED_IN, 0);
    TEST_CHECK(login(second, 200) && nothingToSend());
}

static void testRequests(int first, int second) {
    Request a = {}, b = {}, c = {};
    TEST_CHECK(submit(first, 123) && submit(second, 456) && cancel(first, 9));
    TEST_CHECK(RingBuffer_Count(&g_requests) == 3);
    TEST_CHECK(RingBuffer_Pop(&g_requests, &a) && RingBuffer_Pop(&g_requests, &b) && RingBuffer_Pop(&g_requests, &c));

    TEST_CHECK(a.msg_type == MSG_SUBMIT_OFFER && a.trader_id == 100 && a.side == SIDE_SELL && a.hour == 13);
    TEST_CHECK(a.price_cents == 4800 && a.qty_kwh == 15000 && a.client_ts_us == 123);
    TEST_CHECK(b.trader_id == 200 && b.client_ts_us == 456);
    TEST_CHECK(c.msg_type == MSG_CANCEL_OFFER && c.trader_id == 100 && c.hour == 13 && c.offer_id == 9);
    TEST_CHECK(a.seq_num > 0 && b.seq_num == a.seq_num + 1 && c.seq_num == b.seq_num + 1);
    TEST_CHECK(nothingToSend());
}

static void testProtocolViolations(int session) {
    uint8_t body[PROTOCOL_MAX_BODY_SIZE] = {};
    TEST_CHECK(!process(session, MSG_OFFER_ACK, body, BODY_SIZE_OFFER_ACK)); /* salje ih samo server */
    TEST_CHECK(!process(session, MSG_HOUR_RESULT, body, BODY_SIZE_HOUR_RESULT));
    TEST_CHECK(!process(session, MSG_SUBMIT_OFFER, body, BODY_SIZE_SUBMIT_OFFER - 1));
    TEST_CHECK(RingBuffer_Count(&g_requests) == 0);
}

void runRequestHandlerTests() {
    TEST_CHECK(initWinsock());
    TEST_CHECK(Sessions_Init());
    TEST_CHECK(RingBuffer_Init(&g_requests, 16, 0));
    /* Handler ne koristi soket direktno, pa nije potrebna prava konekcija. */
    const int first = Sessions_Add(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    const int second = Sessions_Add(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));

    TEST_SECTION("Obrada zahteva: prijava i zahtevi pre prijave");
    testLogin(first, second);
    TEST_SECTION("Obrada zahteva: SUBMIT i CANCEL u kruzni bafer");
    testRequests(first, second);
    TEST_SECTION("Obrada zahteva: krsenje protokola");
    testProtocolViolations(first);

    RingBuffer_Destroy(&g_requests);
    Sessions_Destroy();
    cleanupWinsock();
}
