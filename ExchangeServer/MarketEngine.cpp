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
