/*
 * UnitTests - zajednicki ulaz za jedinicne testove.
 *  - Testovi struktura podataka (Domain, DynamicArray, OfferHashTable, OfferHeap) su ispod.
 *  - Scenariji trzista 1-5, konkurentni test i evaluator su u MarketTests.cpp (runMarketTests).
 *  - Testovi mrezne biblioteke su u NetworkTests.cpp (runNetworkTests).
 * Na kraju se ispisuje zbirni rezultat obe grupe.
 */
#include <stdio.h>
#include <crtdbg.h>
#include "Domain.h"
#include "DynamicArray.h"
#include "OfferHashTable.h"
#include "OfferHeap.h"
#include "../ExchangeServer/MarketEngine.h"
#include "../ExchangeServer/Market.h"
#include "../ExchangeServer/ServerGlobals.h"
#include "RingBuffer.h"
#include "Protocol.h"
#include "TestFramework.h"
#include "NetworkTests.h"
#include "RingBufferTests.h"
#include "FifoQueueTests.h"
#include "MarketTests.h"
#include "SessionTests.h"
#include "AcceptorTests.h"
#include "RequestHandlerTests.h"
#include "SenderTests.h"
#include "CommandReaderTests.h"
#include "ClientTests.h"
#include "LatencyTests.h"

/* Brojaci za TestFramework.h (mrezni testovi). */
int g_testChecks = 0;
int g_testFailures = 0;

/* Brojaci za testove struktura podataka. */
static int gPassed = 0;
static int gFailed = 0;

#define CHECK(condition) do { \
    if (condition) ++gPassed; \
    else { ++gFailed; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); } \
} while (0)

static Offer MakeOffer(uint64_t offerId, uint64_t traderId, OfferSide side,
    uint64_t priceCents, uint64_t quantity, uint64_t sequenceNumber) {
    Offer offer = {};
    offer.offerId = offerId;
    offer.traderId = traderId;
    offer.side = side;
    offer.priceCents = priceCents;
    offer.remainingQuantity = quantity;
    offer.sequenceNumber = sequenceNumber;
    offer.hour = 3;
    return offer;
}

static Offer MakeMarketOffer(uint64_t offerId, uint64_t traderId, OfferSide side,
    uint64_t priceCents, uint64_t quantity, unsigned int hour) {
    Offer offer = MakeOffer(offerId, traderId, side, priceCents, quantity, 0);
    offer.hour = hour;
    return offer;
}

static void TestPriorityRules() {
    Offer buyFirst = MakeOffer(1, 10, OFFER_BUY, 5000, 2, 1);
    Offer buySecond = MakeOffer(2, 11, OFFER_BUY, 5000, 2, 2);
    Offer betterBuy = MakeOffer(3, 12, OFFER_BUY, 5100, 2, 3);
    Offer sellFirst = MakeOffer(4, 13, OFFER_SELL, 4900, 2, 1);
    Offer sellSecond = MakeOffer(5, 14, OFFER_SELL, 4900, 2, 2);
    Offer betterSell = MakeOffer(6, 15, OFFER_SELL, 4800, 2, 3);

    CHECK(HasHigherPriority(buyFirst, buySecond));
    CHECK(HasHigherPriority(betterBuy, buyFirst));
    CHECK(HasHigherPriority(sellFirst, sellSecond));
    CHECK(HasHigherPriority(betterSell, sellFirst));
}

static void TestDynamicArray() {
    DynamicArray<Transaction> log;
    for (uint64_t i = 0; i < 40; ++i) {
        Transaction transaction = {};
        transaction.quantity = i + 1;
        CHECK(log.append(transaction));
    }
    CHECK(log.size() == 40);
    CHECK(log.capacity() >= 40);
    for (size_t i = 0; i < log.size(); ++i) CHECK(log[i].quantity == i + 1);
    log.clear();
    CHECK(log.empty());
    CHECK(log.capacity() >= 40);
}

static void TestOfferHashTable() {
    OfferHashTable table(2);
    Offer first = MakeOffer(1, 100, OFFER_BUY, 4000, 5, 1);
    Offer third = MakeOffer(3, 300, OFFER_SELL, 4500, 5, 3);
    Offer fifth = MakeOffer(5, 500, OFFER_BUY, 4100, 5, 5);
    CHECK(table.insert(first, 0));
    CHECK(table.insert(third, 4));
    CHECK(table.insert(fifth, 8));
    CHECK(!table.insert(first, 9));
    CHECK(table.size() == 3);
    CHECK(table.find(3) && table.find(3)->heapIndex == 4);
    CHECK(table.find(3)->ownerTraderId == 300);
    CHECK(table.updateIndex(3, 1));
    CHECK(table.find(3)->heapIndex == 1);
    CHECK(table.remove(3));
    CHECK(table.find(3) == 0);
    CHECK(table.remove(1));
    CHECK(table.remove(5));
    CHECK(table.size() == 0);
}

static void TestOfferHeapsAndIndex() {
    OfferHashTable buyIndex;
    OfferHeap buyHeap;
    buyHeap.initialize(OFFER_BUY, &buyIndex);
    Offer offers[] = {
        MakeOffer(10, 1, OFFER_BUY, 5000, 1, 5),
        MakeOffer(11, 2, OFFER_BUY, 5100, 1, 9),
        MakeOffer(12, 3, OFFER_BUY, 5100, 1, 2),
        MakeOffer(13, 4, OFFER_BUY, 4900, 1, 1)
    };
    for (size_t i = 0; i < 4; ++i) {
        CHECK(buyIndex.insert(offers[i], i));
        CHECK(buyHeap.insert(offers[i]));
    }
    CHECK(buyHeap.top()->offerId == 12);
    Offer removed = {};
    CHECK(buyHeap.removeTop(&removed));
    CHECK(removed.offerId == 12);
    CHECK(buyIndex.find(12) == 0);
    CHECK(buyHeap.top()->offerId == 11);
    OfferIndexEntry* entry = buyIndex.find(10);
    CHECK(entry && buyHeap.at(entry->heapIndex)->offerId == 10);
    CHECK(buyHeap.removeAt(entry->heapIndex, &removed));
    CHECK(removed.offerId == 10);
    CHECK(buyIndex.find(10) == 0);

    OfferHashTable sellIndex;
    OfferHeap sellHeap;
    sellHeap.initialize(OFFER_SELL, &sellIndex);
    Offer sellA = MakeOffer(20, 1, OFFER_SELL, 5100, 1, 4);
    Offer sellB = MakeOffer(21, 2, OFFER_SELL, 4900, 1, 7);
    Offer sellC = MakeOffer(22, 3, OFFER_SELL, 4900, 1, 3);
    Offer sells[] = { sellA, sellB, sellC };
    for (size_t i = 0; i < 3; ++i) {
        CHECK(sellIndex.insert(sells[i], i));
        CHECK(sellHeap.insert(sells[i]));
    }
    CHECK(sellHeap.top()->offerId == 22);
}

static void TestLargeHeapOrdering() {
    const size_t count = 1000;
    Offer offers[count] = {};
    bool active[count] = {};
    OfferHashTable index(1031);
    OfferHeap heap;
    heap.initialize(OFFER_BUY, &index);

    for (size_t i = 0; i < count; ++i) {
        offers[i] = MakeOffer(1000 + i, 2000 + i, OFFER_BUY,
            5000 + ((i * 37) % 17), 1, i + 1);
        active[i] = true;
        CHECK(index.insert(offers[i], i));
        CHECK(heap.insert(offers[i]));
    }

    for (size_t removedCount = 0; removedCount < count; ++removedCount) {
        size_t expected = count;
        for (size_t i = 0; i < count; ++i) {
            if (active[i] && (expected == count || HasHigherPriority(offers[i], offers[expected]))) {
                expected = i;
            }
        }
        CHECK(expected != count);
        CHECK(heap.top() && heap.top()->offerId == offers[expected].offerId);
        Offer removed = {};
        CHECK(heap.removeTop(&removed));
        CHECK(removed.offerId == offers[expected].offerId);
        CHECK(index.find(removed.offerId) == 0);
        active[expected] = false;
    }
    CHECK(heap.empty());
    CHECK(index.size() == 0);
}

static void TestHourlyMarketIsolationAndValidation() {
    MarketEngine engine;
    MarketSnapshot snapshot = {};
    DynamicArray<Transaction> trades;
    Offer first = MakeMarketOffer(100, 10, OFFER_BUY, 5000, 7, 4);
    Offer second = MakeMarketOffer(101, 11, OFFER_BUY, 5000, 3, 4);
    Offer otherHour = MakeMarketOffer(102, 12, OFFER_SELL, 5400, 2, 5);

    CHECK(engine.submitOffer(first, &trades) == ENGINE_OK);
    CHECK(trades.empty());
    CHECK(engine.submitOffer(second, &trades) == ENGINE_OK);
    CHECK(engine.submitOffer(otherHour, &trades) == ENGINE_OK);
    CHECK(engine.getSnapshot(4, &snapshot) == ENGINE_OK);
    CHECK(snapshot.status == MARKET_OPEN);
    CHECK(snapshot.buyOfferCount == 2);
    CHECK(snapshot.sellOfferCount == 0);
    CHECK(snapshot.hasBestBuy && snapshot.bestBuy.offerId == 100);
    CHECK(snapshot.bestBuy.sequenceNumber == 1);
    CHECK(engine.getSnapshot(5, &snapshot) == ENGINE_OK);
    CHECK(snapshot.buyOfferCount == 0);
    CHECK(snapshot.sellOfferCount == 1);
    CHECK(engine.submitOffer(first, 0) == ENGINE_DUPLICATE_OFFER);

    Offer invalidHour = MakeMarketOffer(103, 13, OFFER_BUY, 5000, 1, MarketEngine::HOUR_COUNT);
    Offer invalidQuantity = MakeMarketOffer(104, 14, OFFER_BUY, 5000, 0, 6);
    CHECK(engine.submitOffer(invalidHour, 0) == ENGINE_INVALID_HOUR);
    CHECK(engine.submitOffer(invalidQuantity, 0) == ENGINE_INVALID_OFFER);
}

static void TestMakerPriceAndPartialFill() {
    MarketEngine engine;
    DynamicArray<Transaction> trades;
    MarketSnapshot snapshot = {};
    Offer sell = MakeMarketOffer(200, 20, OFFER_SELL, 4800, 15, 8);
    Offer buy = MakeMarketOffer(201, 21, OFFER_BUY, 5200, 10, 8);

    CHECK(engine.submitOffer(sell, 0) == ENGINE_OK);
    CHECK(engine.submitOffer(buy, &trades) == ENGINE_OK);
    CHECK(trades.size() == 1);
    CHECK(trades[0].sellOfferId == 200);
    CHECK(trades[0].buyOfferId == 201);
    CHECK(trades[0].quantity == 10);
    CHECK(trades[0].priceCents == 4800);
    CHECK(engine.getSnapshot(8, &snapshot) == ENGINE_OK);
    CHECK(snapshot.transactionCount == 1);
    CHECK(snapshot.buyOfferCount == 0);
    CHECK(snapshot.sellOfferCount == 1);
    CHECK(snapshot.hasBestSell && snapshot.bestSell.offerId == 200);
    CHECK(snapshot.bestSell.remainingQuantity == 5);

    Transaction persisted = {};
    CHECK(engine.getTransaction(8, 0, &persisted));
    CHECK(persisted.priceCents == 4800 && persisted.quantity == 10);
}

static void TestMultipleMatchesInSellPriorityOrder() {
    MarketEngine engine;
    DynamicArray<Transaction> trades;
    MarketSnapshot snapshot = {};
    const unsigned int hour = 12;
    CHECK(engine.submitOffer(MakeMarketOffer(300, 30, OFFER_SELL, 4900, 10, hour), 0) == ENGINE_OK);
    CHECK(engine.submitOffer(MakeMarketOffer(301, 31, OFFER_SELL, 5000, 10, hour), 0) == ENGINE_OK);
    CHECK(engine.submitOffer(MakeMarketOffer(302, 32, OFFER_SELL, 5100, 10, hour), 0) == ENGINE_OK);
    CHECK(engine.submitOffer(MakeMarketOffer(303, 33, OFFER_BUY, 5500, 30, hour), &trades) == ENGINE_OK);
    CHECK(trades.size() == 3);
    CHECK(trades[0].sellOfferId == 300 && trades[0].priceCents == 4900);
    CHECK(trades[1].sellOfferId == 301 && trades[1].priceCents == 5000);
    CHECK(trades[2].sellOfferId == 302 && trades[2].priceCents == 5100);
    CHECK(engine.getSnapshot(hour, &snapshot) == ENGINE_OK);
    CHECK(snapshot.transactionCount == 3);
    CHECK(snapshot.buyOfferCount == 0 && snapshot.sellOfferCount == 0);
}

static void TestWorkerThreadProcessesSubmitRequest() {
    MarketConfig config = { 60000, 60000 };
    RingBuffer requests = {};
    CHECK(Market_InitAll(&config));
    CHECK(RingBuffer_Init(&requests, 4, g_shutdownEvent));

    HANDLE worker = CreateThread(0, 0, WorkerThread, &requests, 0, 0);
    CHECK(worker != 0);
    Request request = {};
    request.msg_type = MSG_SUBMIT_OFFER;
    request.side = SIDE_BUY;
    request.hour = 2;
    request.trader_id = 700;
    request.seq_num = 900;
    request.offer_id = 900;
    request.price_cents = 5100;
    request.qty_kwh = 8;
    CHECK(RingBuffer_Push(&requests, &request));

    MarketSnapshot snapshot = {};
    bool processed = false;
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (Market_GetSnapshot(2, &snapshot) && snapshot.buyOfferCount == 1) {
            processed = true;
            break;
        }
        Sleep(10);
    }
    CHECK(processed);
    CHECK(snapshot.hasBestBuy && snapshot.bestBuy.offerId == 900);
    CHECK(snapshot.bestBuy.sequenceNumber == 900);

    SetEvent(g_shutdownEvent);
    CHECK(WaitForSingleObject(worker, 2000) == WAIT_OBJECT_0);
    CloseHandle(worker);
    RingBuffer_Destroy(&requests);
    Market_DestroyAll();
}

static void TestMarketCloserThreadClosesHours() {
    MarketConfig config = { 1, 1 };
    CHECK(Market_InitAll(&config));
    HANDLE closer = CreateThread(0, 0, MarketCloserThread, 0, 0, 0);
    CHECK(closer != 0);
    CHECK(WaitForSingleObject(closer, 5000) == WAIT_OBJECT_0);

    MarketSnapshot first = {};
    MarketSnapshot last = {};
    CHECK(Market_GetSnapshot(0, &first));
    CHECK(Market_GetSnapshot(MarketEngine::HOUR_COUNT - 1, &last));
    CHECK(first.status == MARKET_CLOSED);
    CHECK(last.status == MARKET_CLOSED);
    CloseHandle(closer);
    Market_DestroyAll();
}

int main() {
    /* Debug build: poredi stanje heap-a pre i posle svih testova (curenje memorije). */
    _CrtMemState before, after, difference;
    _CrtMemCheckpoint(&before);
    (void)before; (void)after; (void)difference; /* u Release-u su _Crt pozivi prazni */

    /* Strukture podataka */
    TestPriorityRules();
    TestDynamicArray();
    TestOfferHashTable();
    TestOfferHeapsAndIndex();
    TestLargeHeapOrdering();
    TestHourlyMarketIsolationAndValidation();
    TestMakerPriceAndPartialFill();
    TestMultipleMatchesInSellPriorityOrder();
    TestWorkerThreadProcessesSubmitRequest();
    TestMarketCloserThreadClosesHours();
    printf("Strukture podataka - passed: %d, failed: %d\n", gPassed, gFailed);

    /* Mrezna biblioteka, kruzni bafer (TestFramework.h brojaci) */
    runNetworkTests();
    runRingBufferTests();
    runFifoQueueTests();
    runMarketTests();
    runSessionTests();
    runAcceptorTests();
    runRequestHandlerTests();
    runSenderTests();
    runCommandReaderTests();
    runClientTests();
    runLatencyTests();

    _CrtMemCheckpoint(&after);
    const bool leaked = _CrtMemDifference(&difference, &before, &after) != 0;
    if (leaked) _CrtMemDumpStatistics(&difference);
    TEST_SECTION("Curenje memorije (samo Debug)");
    TEST_CHECK(!leaked);
    printf("Mreza, redovi, trziste i server - passed: %d, failed: %d\n",
           g_testChecks - g_testFailures, g_testFailures);

    int failed = gFailed + g_testFailures;
    printf("\nTests passed: %d, failed: %d\n", gPassed + g_testChecks - g_testFailures, failed);
    return failed == 0 ? 0 : 1;
}
