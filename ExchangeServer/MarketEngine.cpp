#include "MarketEngine.h"

namespace {
class CriticalSectionGuard {
public:
    explicit CriticalSectionGuard(CRITICAL_SECTION* lock) : lock_(lock) { EnterCriticalSection(lock_); }
    ~CriticalSectionGuard() { LeaveCriticalSection(lock_); }
private:
    CRITICAL_SECTION* lock_;
    CriticalSectionGuard(const CriticalSectionGuard&) = delete;
    CriticalSectionGuard& operator=(const CriticalSectionGuard&) = delete;
};
}

MarketEngine::HourMarket::HourMarket()
    : status(MARKET_OPEN), offerIndex(257) {
    InitializeCriticalSection(&lock);
    buyOrders.initialize(OFFER_BUY, &offerIndex);
    sellOrders.initialize(OFFER_SELL, &offerIndex);
}

MarketEngine::HourMarket::~HourMarket() {
    DeleteCriticalSection(&lock);
}

MarketEngine::MarketEngine() : nextSequence_(0) {}

MarketEngine::~MarketEngine() {}

bool MarketEngine::isValidOffer(const Offer& offer) {
    return offer.offerId != 0 && offer.traderId != 0 && offer.hour < HOUR_COUNT &&
        offer.priceCents != 0 && offer.remainingQuantity != 0 &&
        (offer.side == OFFER_BUY || offer.side == OFFER_SELL);
}

EngineResult MarketEngine::submitOffer(Offer offer, DynamicArray<Transaction>* newTransactions) {
    if (!isValidOffer(offer)) {
        return offer.hour >= HOUR_COUNT ? ENGINE_INVALID_HOUR : ENGINE_INVALID_OFFER;
    }

    HourMarket& market = markets_[offer.hour];
    CriticalSectionGuard guard(&market.lock);
    if (market.status == MARKET_CLOSED) return ENGINE_MARKET_CLOSED;
    if (market.offerIndex.find(offer.offerId)) return ENGINE_DUPLICATE_OFFER;

    if (offer.sequenceNumber == 0) {
        offer.sequenceNumber = static_cast<uint64_t>(InterlockedIncrement64(&nextSequence_));
    }
    else {
        const LONGLONG requestedSequence = static_cast<LONGLONG>(offer.sequenceNumber);
        LONGLONG knownSequence = nextSequence_;
        while (knownSequence < requestedSequence &&
            InterlockedCompareExchange64(&nextSequence_, requestedSequence, knownSequence) != knownSequence) {
            knownSequence = nextSequence_;
        }
    }
    if (!market.offerIndex.insert(offer, 0)) return ENGINE_MEMORY_ERROR;

    OfferHeap& orderBook = offer.side == OFFER_BUY ? market.buyOrders : market.sellOrders;
    if (!orderBook.insert(offer)) {
        market.offerIndex.remove(offer.offerId);
        return ENGINE_MEMORY_ERROR;
    }

    return matchOrders(market, newTransactions) ? ENGINE_OK : ENGINE_MEMORY_ERROR;
}

bool MarketEngine::matchOrders(HourMarket& market, DynamicArray<Transaction>* newTransactions) {
    while (!market.buyOrders.empty() && !market.sellOrders.empty()) {
        Offer* bestBuy = market.buyOrders.top();
        Offer* bestSell = market.sellOrders.top();
        if (bestBuy->priceCents < bestSell->priceCents) break;

        Transaction transaction = {};
        transaction.buyOfferId = bestBuy->offerId;
        transaction.sellOfferId = bestSell->offerId;
        transaction.buyerTraderId = bestBuy->traderId;
        transaction.sellerTraderId = bestSell->traderId;
        transaction.quantity = bestBuy->remainingQuantity < bestSell->remainingQuantity
            ? bestBuy->remainingQuantity : bestSell->remainingQuantity;
        transaction.priceCents = bestBuy->sequenceNumber < bestSell->sequenceNumber
            ? bestBuy->priceCents : bestSell->priceCents;
        transaction.hour = bestBuy->hour;

        if (!market.transactionLog.append(transaction)) return false;
        if (newTransactions && !newTransactions->append(transaction)) return false;

        bestBuy->remainingQuantity -= transaction.quantity;
        bestSell->remainingQuantity -= transaction.quantity;
        if (bestBuy->remainingQuantity == 0) market.buyOrders.removeTop();
        if (bestSell->remainingQuantity == 0) market.sellOrders.removeTop();
    }
    return true;
}

EngineResult MarketEngine::getSnapshot(unsigned int hour, MarketSnapshot* snapshot) const {
    if (!snapshot) return ENGINE_INVALID_OFFER;
    if (hour >= HOUR_COUNT) return ENGINE_INVALID_HOUR;

    HourMarket& market = const_cast<HourMarket&>(markets_[hour]);
    CriticalSectionGuard guard(&market.lock);
    *snapshot = {};
    snapshot->status = market.status;
    snapshot->buyOfferCount = market.buyOrders.size();
    snapshot->sellOfferCount = market.sellOrders.size();
    snapshot->transactionCount = market.transactionLog.size();
    const Offer* bestBuy = market.buyOrders.top();
    const Offer* bestSell = market.sellOrders.top();
    snapshot->hasBestBuy = bestBuy != 0;
    snapshot->hasBestSell = bestSell != 0;
    if (bestBuy) snapshot->bestBuy = *bestBuy;
    if (bestSell) snapshot->bestSell = *bestSell;
    return ENGINE_OK;
}

bool MarketEngine::getTransaction(unsigned int hour, size_t index, Transaction* transaction) const {
    if (!transaction || hour >= HOUR_COUNT) return false;

    HourMarket& market = const_cast<HourMarket&>(markets_[hour]);
    CriticalSectionGuard guard(&market.lock);
    if (index >= market.transactionLog.size()) return false;
    *transaction = market.transactionLog[index];
    return true;
}

EngineResult MarketEngine::closeHour(unsigned int hour) {
    if (hour >= HOUR_COUNT) return ENGINE_INVALID_HOUR;

    HourMarket& market = markets_[hour];
    CriticalSectionGuard guard(&market.lock);
    if (market.status == MARKET_CLOSED) return ENGINE_MARKET_CLOSED;
    market.status = MARKET_CLOSED;
    return ENGINE_OK;
}
