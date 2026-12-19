#include "MarketTests.h"
#include "TestFramework.h"
#include "NotifyRecorder.h"
#include "OfferHeap.h"
#include "RingBuffer.h"
#include "../ExchangeServer/Market.h"
#include "../ExchangeServer/ServerGlobals.h"
#include "../TraderClient/Evaluator.h"
#include <string.h>

/* ---------- Pomocne funkcije ---------- */

/* Jednostavan deterministicki generator, da se neuspeh moze ponoviti. */
static uint32_t nextRandom(uint32_t* state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

static const int MAX_WORKERS = 4;

/* Trziste sa radnim nitima, kao u serveru, ali bez mreze. */
struct TestServer {
    RingBuffer requests;
    HANDLE workers[MAX_WORKERS];
    int workerCount;
    uint64_t nextSeq;
    int sent;
};

static void startServer(TestServer* s, uint64_t firstCloseMs, uint64_t hourIntervalMs, int workerCount) {
    MarketConfig config = { firstCloseMs, hourIntervalMs };
    Recorder_Reset();
    s->workerCount = workerCount;
    s->nextSeq = 0;
    s->sent = 0;
    TEST_CHECK(Market_InitAll(&config));
    TEST_CHECK(RingBuffer_Init(&s->requests, 64, g_shutdownEvent));
    for (int i = 0; i < workerCount; ++i) {
        s->workers[i] = CreateThread(0, 0, WorkerThread, &s->requests, 0, 0);
        TEST_CHECK(s->workers[i] != 0);
    }
}

static void stopServer(TestServer* s) {
    SetEvent(g_shutdownEvent);
    TEST_CHECK(WaitForMultipleObjects(s->workerCount, s->workers, TRUE, 5000) == WAIT_OBJECT_0);
    for (int i = 0; i < s->workerCount; ++i) CloseHandle(s->workers[i]);
    RingBuffer_Destroy(&s->requests);
    Market_DestroyAll();
}

/* Salje zahtev i ceka odgovor, pa je redosled obrade u scenarijima poznat. */
static void sendAndWait(TestServer* s, const Request* r) {
    TEST_CHECK(RingBuffer_Push(&s->requests, r));
    TEST_CHECK(Recorder_WaitReplies(++s->sent, 5000));
}

/* Vraca offer_id nove ponude; client_ts_us je 1000 + offer_id. */
static uint64_t submit(TestServer* s, uint32_t trader, uint8_t side, uint8_t hour, uint64_t price, uint64_t qty) {
    Request r = {};
    r.msg_type = MSG_SUBMIT_OFFER;
    r.trader_id = trader;
    r.side = side;
    r.hour = hour;
    r.price_cents = price;
    r.qty_kwh = qty;
    r.seq_num = ++s->nextSeq;
    r.client_ts_us = 1000 + r.seq_num;
    sendAndWait(s, &r);
    return r.seq_num;
}

static void cancel(TestServer* s, uint32_t trader, uint8_t hour, uint64_t offerId) {
    Request r = {};
    r.msg_type = MSG_CANCEL_OFFER;
    r.trader_id = trader;
    r.hour = hour;
    r.offer_id = offerId;
    r.seq_num = ++s->nextSeq;
    sendAndWait(s, &r);
}

/* Proverava poslednju gresku. */
static void checkLastError(uint32_t trader, uint16_t code, uint64_t refId) {
    NotifyRecord r = {};
    TEST_CHECK(Recorder_Get(MSG_ERROR, Recorder_Count(MSG_ERROR) - 1, &r));
    TEST_CHECK(r.traderId == trader && r.error.error_code == code && r.error.ref_id == refId);
}

/* Proverava n-tu TRADE_EXEC poruku. */
static void checkTrade(int n, uint32_t trader, uint64_t offerId, uint8_t side, uint64_t price,
                       uint64_t qty, uint64_t remaining, bool taker) {
    NotifyRecord r = {};
    TEST_CHECK(Recorder_Get(MSG_TRADE_EXEC, n, &r));
    TEST_CHECK(r.traderId == trader && r.trade.offer_id == offerId && r.trade.side == side);
    TEST_CHECK(r.trade.exec_price_cents == price && r.trade.exec_qty_kwh == qty);
    TEST_CHECK(r.trade.remaining_qty_kwh == remaining && r.isTaker == taker);
    TEST_CHECK(r.trade.client_ts_us == 1000 + offerId);
    TEST_CHECK(r.trade.tx_id != 0);
}

/* ---------- Heap i hash indeks (5.1) ---------- */

/* Svaki element mora biti u hash tabeli na tacnoj poziciji i ispod roditelja po prioritetu. */
static bool heapIsConsistent(OfferHeap* heap, OfferHashTable* index) {
    if (heap->size() != index->size()) return false;
    for (size_t i = 0; i < heap->size(); ++i) {
        const OfferIndexEntry* entry = index->find(heap->at(i)->offerId);
        if (!entry || entry->heapIndex != i) return false;
        if (i > 0 && HasHigherPriority(*heap->at(i), *heap->at((i - 1) / 2))) return false;
    }
    return true;
}

static void testHeapRandomRemoval(OfferSide side) {
    OfferHashTable index(31); /* malo lanaca, pa ima mnogo kolizija */
    OfferHeap heap;
    heap.initialize(side, &index);
    uint32_t random = 39;
    bool ok = true;
    for (uint64_t i = 1; i <= 1000; ++i) {
        Offer offer = {};
        offer.offerId = i;
        offer.sequenceNumber = i;
        offer.traderId = 1;
        offer.side = side;
        offer.priceCents = 4000 + nextRandom(&random) % 50;
        offer.remainingQuantity = 1;
        ok = ok && index.insert(offer, 0) && heap.insert(offer) && heapIsConsistent(&heap, &index);
    }
    TEST_CHECK(ok);
    while (!heap.empty()) {
        Offer removed = {};
        ok = ok && heap.removeAt(nextRandom(&random) % heap.size(), &removed) &&
            !index.find(removed.offerId) && heapIsConsistent(&heap, &index);
    }
    TEST_CHECK(ok);
    TEST_CHECK(!heap.removeAt(0));
}

/* ---------- Scenariji (5.2) ---------- */

static void testScenario1ExactMatch() {
    TestServer s;
    startServer(&s, 3600000, 3600000, 2);
    const uint64_t buy = submit(&s, 1, SIDE_BUY, 10, 5000, 10000);
    const uint64_t sell = submit(&s, 2, SIDE_SELL, 10, 5000, 10000);
    stopServer(&s);

    TEST_CHECK(Recorder_Count(MSG_TRADE_EXEC) == 2);
    checkTrade(0, 1, buy, SIDE_BUY, 5000, 10000, 0, false);
    checkTrade(1, 2, sell, SIDE_SELL, 5000, 10000, 0, true);

    NotifyRecord ack = {};
    TEST_CHECK(Recorder_Get(MSG_OFFER_ACK, 0, &ack));
    TEST_CHECK(ack.traderId == 1 && ack.ack.offer_id == buy && ack.ack.hour == 10);
    TEST_CHECK(ack.ack.status == OFFER_STATUS_ACTIVE && ack.ack.client_ts_us == 1000 + buy);
}

static void testScenarios2And4() {
    TestServer s;
    MarketSnapshot snapshot = {};
    startServer(&s, 3600000, 3600000, 2);

    /* Scenario 2: delimicno ispunjenje po ceni maker-a. */
    const uint64_t sell = submit(&s, 1, SIDE_SELL, 7, 4800, 15000);
    const uint64_t buy = submit(&s, 2, SIDE_BUY, 7, 5200, 10000);
    TEST_CHECK(Market_GetSnapshot(7, &snapshot));
    TEST_CHECK(snapshot.sellOfferCount == 1 && snapshot.buyOfferCount == 0);
    TEST_CHECK(snapshot.bestSell.remainingQuantity == 5000);

    /* Scenario 4: tudje povlacenje se odbija, vlasnik povlaci ostatak. */
    cancel(&s, 2, 7, sell);
    checkLastError(2, ERR_UNAUTHORIZED_CANCEL, sell);
    cancel(&s, 1, 7, sell);
    NotifyRecord ack = {};
    TEST_CHECK(Recorder_Get(MSG_OFFER_ACK, 2, &ack));
    TEST_CHECK(ack.traderId == 1 && ack.ack.offer_id == sell);
    TEST_CHECK(ack.ack.status == OFFER_STATUS_CANCELLED && ack.ack.client_ts_us == 0);
    TEST_CHECK(Market_GetSnapshot(7, &snapshot));
    TEST_CHECK(snapshot.sellOfferCount == 0 && snapshot.transactionCount == 1);

    /* Vec povucena i vec ispunjena ponuda daju istu gresku; pogresan sat takodje. */
    cancel(&s, 1, 7, sell);
    checkLastError(1, ERR_OFFER_NOT_FOUND, sell);
    cancel(&s, 2, 7, buy);
    checkLastError(2, ERR_OFFER_NOT_FOUND, buy);
    cancel(&s, 1, 24, sell);
    checkLastError(1, ERR_INVALID_REQUEST, sell);
    stopServer(&s);

    TEST_CHECK(Recorder_Count(MSG_TRADE_EXEC) == 2);
    checkTrade(0, 2, buy, SIDE_BUY, 4800, 10000, 0, true);
    checkTrade(1, 1, sell, SIDE_SELL, 4800, 10000, 5000, false);
}

static void testScenario3MultipleMatches() {
    TestServer s;
    startServer(&s, 3600000, 3600000, 2);
    const uint64_t c = submit(&s, 3, SIDE_SELL, 0, 5100, 10000);
    const uint64_t a = submit(&s, 1, SIDE_SELL, 0, 4900, 10000);
    const uint64_t b = submit(&s, 2, SIDE_SELL, 0, 5000, 10000);
    const uint64_t buy = submit(&s, 4, SIDE_BUY, 0, 5500, 30000);
    stopServer(&s);

    TEST_CHECK(Recorder_Count(MSG_TRADE_EXEC) == 6);
    checkTrade(0, 4, buy, SIDE_BUY, 4900, 10000, 20000, true);
    checkTrade(1, 1, a, SIDE_SELL, 4900, 10000, 0, false);
    checkTrade(2, 4, buy, SIDE_BUY, 5000, 10000, 10000, true);
    checkTrade(3, 2, b, SIDE_SELL, 5000, 10000, 0, false);
    checkTrade(4, 4, buy, SIDE_BUY, 5100, 10000, 0, true);
    checkTrade(5, 3, c, SIDE_SELL, 5100, 10000, 0, false);
}

static void testInvalidRequests() {
    TestServer s;
    startServer(&s, 3600000, 3600000, 1);
    uint64_t id = submit(&s, 5, SIDE_BUY, 24, 5000, 1);
    checkLastError(5, ERR_INVALID_REQUEST, 1000 + id);
    id = submit(&s, 5, 2, 1, 5000, 1);
    checkLastError(5, ERR_INVALID_REQUEST, 1000 + id);
    id = submit(&s, 5, SIDE_BUY, 1, 0, 1);
    checkLastError(5, ERR_INVALID_REQUEST, 1000 + id);
    id = submit(&s, 5, SIDE_BUY, 1, 5000, 0);
    checkLastError(5, ERR_INVALID_REQUEST, 1000 + id);
    id = submit(&s, 5, SIDE_BUY, 1, MAX_PRICE_CENTS + 1, 1);
    checkLastError(5, ERR_INVALID_REQUEST, 1000 + id);
    id = submit(&s, 5, SIDE_BUY, 1, 5000, MAX_QUANTITY_KWH + 1);
    checkLastError(5, ERR_INVALID_REQUEST, 1000 + id);
    TEST_CHECK(Recorder_Count(MSG_ERROR) == 6 && Recorder_Count(MSG_OFFER_ACK) == 0);
    submit(&s, 5, SIDE_BUY, 1, MAX_PRICE_CENTS, MAX_QUANTITY_KWH);
    TEST_CHECK(Recorder_Count(MSG_OFFER_ACK) == 1);
    stopServer(&s);
}

static void testScenario5CloseHour() {
    TestServer s;
    startServer(&s, 1000, 3000, 2); /* sat 0 posle 1 s, zatim deltaT = 3 s */
    /* Transakcije 3 @ 5000 i 2 @ 5001: prosek 5000,4 -> 5000. */
    submit(&s, 1, SIDE_SELL, 0, 5000, 3);
    submit(&s, 1, SIDE_SELL, 0, 5001, 2);
    const uint64_t buy = submit(&s, 2, SIDE_BUY, 0, 5100, 9);
    /* Sat 1: 1 @ 5000 i 1 @ 5001, prosek 5000,5 -> 5001 (half-up). */
    submit(&s, 1, SIDE_SELL, 1, 5000, 1);
    submit(&s, 1, SIDE_SELL, 1, 5001, 1);
    submit(&s, 2, SIDE_BUY, 1, 5001, 2);

    HANDLE closer = CreateThread(0, 0, MarketCloserThread, 0, 0, 0);
    TEST_CHECK(closer != 0);
    TEST_CHECK(WaitForSingleObject(closer, 2000) == WAIT_TIMEOUT); /* sat 0 zatvoren, sat 1 jos nije */

    NotifyRecord r = {};
    TEST_CHECK(Recorder_Count(MSG_HOUR_RESULT) == 1 && Recorder_Count(MSG_OFFER_EXPIRED) == 1);
    TEST_CHECK(Recorder_Get(MSG_HOUR_RESULT, 0, &r));
    TEST_CHECK(r.result.hour == 0 && r.result.total_qty_kwh == 5 && r.result.avg_price_cents == 5000);
    TEST_CHECK(Recorder_Get(MSG_OFFER_EXPIRED, 0, &r));
    TEST_CHECK(r.traderId == 2 && r.expired.offer_id == buy && r.expired.unfulfilled_qty_kwh == 4);

    MarketSnapshot snapshot = {};
    TEST_CHECK(Market_GetSnapshot(0, &snapshot));
    TEST_CHECK(snapshot.status == MARKET_CLOSED && snapshot.buyOfferCount == 0);

    /* Zakasnela ponuda i povlacenje. */
    const uint64_t late = submit(&s, 1, SIDE_SELL, 0, 5000, 1);
    checkLastError(1, ERR_MARKET_CLOSED, 1000 + late);
    cancel(&s, 2, 0, buy);
    checkLastError(2, ERR_MARKET_CLOSED, buy);

    TEST_CHECK(WaitForSingleObject(closer, 3000) == WAIT_TIMEOUT);
    TEST_CHECK(Recorder_Get(MSG_HOUR_RESULT, 1, &r));
    TEST_CHECK(r.result.hour == 1 && r.result.total_qty_kwh == 2 && r.result.avg_price_cents == 5001);

    /* Gasenje odmah prekida cekanje na sledeci sat; nit mora da se zavrsi pre Market_DestroyAll. */
    SetEvent(g_shutdownEvent);
    TEST_CHECK(WaitForSingleObject(closer, 1000) == WAIT_OBJECT_0);
    CloseHandle(closer);
    stopServer(&s);
}

/* ---------- Konkurentna obrada i bilans (5.3) ---------- */

static const int PRODUCERS = 4;
static const int REQUESTS_PER_PRODUCER = 2500;
static const int TOTAL_REQUESTS = PRODUCERS * REQUESTS_PER_PRODUCER;

static volatile LONGLONG g_seq;
static uint64_t g_submitted[TOTAL_REQUESTS + 1]; /* kolicina po offer_id; 0 za povlacenja */
static uint64_t g_settled[TOTAL_REQUESTS + 1];   /* istrgovano + isteklo */
static bool g_cancelled[TOTAL_REQUESTS + 1];

struct ProducerArgs {
    RingBuffer* requests;
    uint32_t traderId;
};

static DWORD WINAPI producerThread(LPVOID param) {
    const ProducerArgs* args = static_cast<ProducerArgs*>(param);
    uint32_t random = args->traderId * 7919;
    Request last = {};
    for (int i = 0; i < REQUESTS_PER_PRODUCER; ++i) {
        Request r = {};
        r.trader_id = args->traderId;
        r.seq_num = static_cast<uint64_t>(InterlockedIncrement64(&g_seq));
        if (last.seq_num != 0 && nextRandom(&random) % 10 == 0) { /* oko 10% povlacenja */
            r.msg_type = MSG_CANCEL_OFFER;
            r.hour = last.hour;
            r.offer_id = last.seq_num;
        }
        else {
            r.msg_type = MSG_SUBMIT_OFFER;
            r.side = static_cast<uint8_t>(nextRandom(&random) % 2);
            r.hour = static_cast<uint8_t>(nextRandom(&random) % 24);
            r.price_cents = 4900 + nextRandom(&random) % 200;
            r.qty_kwh = 1 + nextRandom(&random) % 1000;
            g_submitted[r.seq_num] = r.qty_kwh;
            last = r;
        }
        if (!RingBuffer_Push(args->requests, &r)) return 1;
    }
    return 0;
}

static void testConcurrentBalance() {
    TestServer s;
    memset(g_submitted, 0, sizeof(g_submitted));
    memset(g_settled, 0, sizeof(g_settled));
    memset(g_cancelled, 0, sizeof(g_cancelled));
    g_seq = 0;
    startServer(&s, 1, 1, MAX_WORKERS);

    HANDLE producers[PRODUCERS];
    ProducerArgs args[PRODUCERS];
    for (int i = 0; i < PRODUCERS; ++i) {
        args[i].requests = &s.requests;
        args[i].traderId = static_cast<uint32_t>(i + 1);
        producers[i] = CreateThread(0, 0, producerThread, &args[i], 0, 0);
        TEST_CHECK(producers[i] != 0);
    }
    TEST_CHECK(WaitForMultipleObjects(PRODUCERS, producers, TRUE, 30000) == WAIT_OBJECT_0);
    for (int i = 0; i < PRODUCERS; ++i) CloseHandle(producers[i]);
    TEST_CHECK(Recorder_WaitReplies(TOTAL_REQUESTS, 30000));

    HANDLE closer = CreateThread(0, 0, MarketCloserThread, 0, 0, 0);
    TEST_CHECK(closer != 0);
    TEST_CHECK(WaitForSingleObject(closer, 10000) == WAIT_OBJECT_0);
    CloseHandle(closer);
    stopServer(&s);

    /* Svaki zahtev dobija tacno jedan odgovor. */
    TEST_CHECK(!Recorder_Overflowed());
    TEST_CHECK(Recorder_Count(MSG_OFFER_ACK) + Recorder_Count(MSG_ERROR) == TOTAL_REQUESTS);
    TEST_CHECK(Recorder_Count(MSG_TRADE_EXEC) > 0);

    Evaluator evaluator;
    Evaluator_Init(&evaluator);
    const NotifyRecord* records = Recorder_Data();
    const int count = Recorder_Count(0);
    for (int i = 0; i < count; ++i) {
        const NotifyRecord& r = records[i];
        if (r.type == MSG_TRADE_EXEC) {
            Evaluator_OnTradeExec(&evaluator, &r.trade);
            g_settled[r.trade.offer_id] += r.trade.exec_qty_kwh;
        }
        else if (r.type == MSG_HOUR_RESULT) Evaluator_OnHourResult(&evaluator, &r.result);
        else if (r.type == MSG_OFFER_EXPIRED) g_settled[r.expired.offer_id] += r.expired.unfulfilled_qty_kwh;
        else if (r.type == MSG_OFFER_ACK && r.ack.status == OFFER_STATUS_CANCELLED) g_cancelled[r.ack.offer_id] = true;
    }
    TEST_CHECK(Evaluator_PrintReport(&evaluator) == 0);
    Evaluator_Destroy(&evaluator);

    /* Nijedan kWh se ne gubi: ponuda je istrgovana ili istekla, osim povucenog ostatka. */
    int wrong = 0;
    for (int id = 1; id <= TOTAL_REQUESTS; ++id) {
        if (g_cancelled[id] ? g_settled[id] >= g_submitted[id] : g_settled[id] != g_submitted[id]) ++wrong;
    }
    TEST_CHECK(wrong == 0);
}

static void testEvaluatorDetectsErrors() {
    Evaluator evaluator;
    Evaluator_Init(&evaluator);
    TradeExecMsg trade = {};
    trade.hour = 5;
    trade.exec_qty_kwh = 10;
    trade.side = SIDE_BUY;
    HourResultMsg result = {};
    result.hour = 5;
    result.total_qty_kwh = 10;

    Evaluator_OnTradeExec(&evaluator, &trade);
    Evaluator_OnHourResult(&evaluator, &result);
    TEST_CHECK(!Evaluator_CheckHour(&evaluator, 5, 0)); /* fali SELL strana */
    trade.side = SIDE_SELL;
    Evaluator_OnTradeExec(&evaluator, &trade);
    Evaluator_OnHourResult(&evaluator, &result);        /* isti rezultat drugog klijenta */
    TEST_CHECK(Evaluator_CheckHour(&evaluator, 5, 0));
    TEST_CHECK(!Evaluator_CheckHour(&evaluator, 6, 0)); /* nema HOUR_RESULT */
    result.total_qty_kwh = 11;
    Evaluator_OnHourResult(&evaluator, &result);        /* klijenti se ne slazu */
    TEST_CHECK(!Evaluator_CheckHour(&evaluator, 5, 0));
    Evaluator_Destroy(&evaluator);
}

void runMarketTests() {
    TEST_SECTION("Heap i hash indeks: 1.000 elemenata, uklanjanje iz sredine");
    testHeapRandomRemoval(OFFER_BUY);
    testHeapRandomRemoval(OFFER_SELL);
    TEST_SECTION("Scenario 1: tacno poklapanje");
    testScenario1ExactMatch();
    TEST_SECTION("Scenariji 2 i 4: delimicno ispunjenje, povlacenje i autorizacija");
    testScenarios2And4();
    TEST_SECTION("Scenario 3: visestruko uparivanje");
    testScenario3MultipleMatches();
    TEST_SECTION("Neispravni zahtevi");
    testInvalidRequests();
    TEST_SECTION("Scenario 5: zatvaranje sata, deltaT = 3 s");
    testScenario5CloseHour();
    TEST_SECTION("Evaluator: otkrivanje neslaganja");
    testEvaluatorDetectsErrors();
    TEST_SECTION("Konkurentno: 10.000 zahteva, 4 radne niti, bilans po satu");
    testConcurrentBalance();
}
