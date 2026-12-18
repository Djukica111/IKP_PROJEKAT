#pragma once

#include <windows.h>
#include "Domain.h"
#include "DynamicArray.h"
#include "OfferHashTable.h"
#include "OfferHeap.h"

enum EngineResult {
    ENGINE_OK = 0,
    ENGINE_INVALID_HOUR,
    ENGINE_INVALID_OFFER,
    ENGINE_MARKET_CLOSED,
    ENGINE_DUPLICATE_OFFER,
    ENGINE_MEMORY_ERROR
};

struct MarketSnapshot {
    MarketStatus status;
    size_t buyOfferCount;
    size_t sellOfferCount;
    size_t transactionCount;
    Offer bestBuy;
    Offer bestSell;
    bool hasBestBuy;
    bool hasBestSell;
};

// Thread-safe in-memory order books for the 24 hours of the next trading day.
class MarketEngine {
public:
    static const unsigned int HOUR_COUNT = 24;

    MarketEngine();
    ~MarketEngine();
    MarketEngine(const MarketEngine&) = delete;
    MarketEngine& operator=(const MarketEngine&) = delete;

    // Adds an offer, assigns its price-time sequence and records every resulting trade.
    EngineResult submitOffer(Offer offer, DynamicArray<Transaction>* newTransactions = 0);

    // Copies a consistent read-only view of one hourly order book.
    EngineResult getSnapshot(unsigned int hour, MarketSnapshot* snapshot) const;

    // Copies one persisted transaction from an hourly transaction log.
    bool getTransaction(unsigned int hour, size_t index, Transaction* transaction) const;

    // Prevents further offers from entering one hour; expiry/statistics follow in a later phase.
    EngineResult closeHour(unsigned int hour);

private:
    struct HourMarket {
        CRITICAL_SECTION lock;
        MarketStatus status;
        OfferHashTable offerIndex;
        OfferHeap buyOrders;
        OfferHeap sellOrders;
        DynamicArray<Transaction> transactionLog;

        HourMarket();
        ~HourMarket();
        HourMarket(const HourMarket&) = delete;
        HourMarket& operator=(const HourMarket&) = delete;
    };

    static bool isValidOffer(const Offer& offer);
    static bool matchOrders(HourMarket& market, DynamicArray<Transaction>* newTransactions);

    HourMarket markets_[HOUR_COUNT];
    volatile LONGLONG nextSequence_;
};
