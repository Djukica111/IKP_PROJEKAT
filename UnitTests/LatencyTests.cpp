#include "LatencyTests.h"
#include "TestFramework.h"
#include "Serialization.h"
#include "../TraderClient/LatencyStats.h"

static void testSummary() {
    LatencyStats empty;
    LatencySummary s = Latency_Summarize(&empty);
    TEST_CHECK(s.count == 0 && s.minUs == 0 && s.averageUs == 0 && s.p95Us == 0 && s.maxUs == 0);

    LatencyStats one;
    Latency_Add(&one, 7);
    s = Latency_Summarize(&one);
    TEST_CHECK(s.count == 1 && s.minUs == 7 && s.averageUs == 7 && s.p95Us == 7 && s.maxUs == 7);

    /* 1..100 izmesano (37 i 101 su uzajamno prosti): P95 je tacno 95. */
    LatencyStats first, second;
    for (uint64_t i = 1; i <= 100; ++i) Latency_Add(i % 2 ? &first : &second, i * 37 % 101);
    Latency_Merge(&first, &second);
    s = Latency_Summarize(&first);
    TEST_CHECK(s.count == 100 && s.minUs == 1 && s.maxUs == 100 && s.p95Us == 95);
    TEST_CHECK(s.averageUs == 51); /* 50,5 se zaokruzuje navise */
    TEST_CHECK(!first.memoryError && second.samples.size() == 50);

    /* Kod malog broja uzoraka rang se zaokruzuje navise: 0,95 * 10 = 9,5 -> deseti. */
    LatencyStats ten;
    for (uint64_t i = 10; i >= 1; --i) Latency_Add(&ten, i);
    TEST_CHECK(Latency_Summarize(&ten).p95Us == 10);
}

static void testMessageSelection() {
    LatencyStats acks, trades;
    uint8_t body[PROTOCOL_MAX_BODY_SIZE];
    MsgHeader header = { BODY_SIZE_OFFER_ACK, MSG_OFFER_ACK, 0 };
    OfferAckMsg ack = { 1, 0, OFFER_STATUS_ACTIVE, 1000 };
    serializeOfferAck(&ack, body);
    Latency_OnMessage(&acks, &trades, &header, body, 1250);
    TEST_CHECK(acks.samples.size() == 1 && acks.samples[0] == 250);

    ack.status = OFFER_STATUS_CANCELLED; /* potvrda povlacenja se ne meri */
    ack.client_ts_us = 0;
    serializeOfferAck(&ack, body);
    Latency_OnMessage(&acks, &trades, &header, body, 1250);
    TEST_CHECK(acks.samples.size() == 1);

    const TradeExecMsg trade = { 1, 1, 0, SIDE_BUY, 5000, 10, 0, 1000 };
    header = { BODY_SIZE_TRADE_EXEC, MSG_TRADE_EXEC, 0 };
    serializeTradeExec(&trade, body);
    Latency_OnMessage(&acks, &trades, &header, body, 1400); /* maker se ne meri */
    TEST_CHECK(trades.samples.empty());
    header.flags = PROTOCOL_FLAG_IS_TAKER;
    Latency_OnMessage(&acks, &trades, &header, body, 1400);
    TEST_CHECK(trades.samples.size() == 1 && trades.samples[0] == 400);
    Latency_OnMessage(&acks, &trades, &header, body, 999); /* oznaka iz buducnosti se odbacuje */
    TEST_CHECK(trades.samples.size() == 1 && acks.samples.size() == 1);
}

void runLatencyTests() {
    TEST_SECTION("Latencija: min, prosek, P95 i max");
    testSummary();
    TEST_SECTION("Latencija: koje poruke se mere");
    testMessageSelection();
}
