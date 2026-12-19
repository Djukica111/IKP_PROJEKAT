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

MarketEngine::MarketEngine() : nextSequence_(0), nextTransactionId_(0) {}

MarketEngine::~MarketEngine() {}

bool MarketEngine::isValidOffer(const Offer& offer) {
    return offer.offerId != 0 && offer.traderId != 0 && offer.hour < HOUR_COUNT &&
        offer.priceCents != 0 && offer.priceCents <= MAX_PRICE_CENTS &&
        offer.remainingQuantity != 0 && offer.remainingQuantity <= MAX_QUANTITY_KWH &&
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

    matchOrders(market, newTransactions);
    return ENGINE_OK;
}

void MarketEngine::matchOrders(HourMarket& market, DynamicArray<Transaction>* newTransactions) {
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
        /* Maker je ponuda sa manjim seq_num i ona odredjuje cenu. */
        transaction.buyerIsTaker = bestBuy->sequenceNumber > bestSell->sequenceNumber;
        transaction.priceCents = transaction.buyerIsTaker ? bestSell->priceCents : bestBuy->priceCents;
        transaction.buyRemaining = bestBuy->remainingQuantity - transaction.quantity;
        transaction.sellRemaining = bestSell->remainingQuantity - transaction.quantity;
        transaction.buyTimestampUs = bestBuy->clientTimestampUs;
        transaction.sellTimestampUs = bestSell->clientTimestampUs;
        transaction.hour = bestBuy->hour;
        transaction.transactionId = static_cast<uint64_t>(InterlockedIncrement64(&nextTransactionId_));

        /* Bez memorije transakcija se ne izvrsava ni delimicno: obe ponude ostaju u knjizi,
           a uparivanje se nastavlja sa sledecom ponudom za ovaj sat. */
        if (newTransactions && !newTransactions->append(transaction)) return;
        if (!market.transactionLog.append(transaction)) {
            if (newTransactions) newTransactions->removeLast();
            return;
        }

        bestBuy->remainingQuantity = transaction.buyRemaining;
        bestSell->remainingQuantity = transaction.sellRemaining;
        if (transaction.buyRemaining == 0) market.buyOrders.removeTop();
        if (transaction.sellRemaining == 0) market.sellOrders.removeTop();
    }
}

EngineResult MarketEngine::cancelOffer(unsigned int hour, uint64_t offerId, uint64_t traderId, Offer* removed) {
    if (hour >= HOUR_COUNT) return ENGINE_INVALID_HOUR;

    HourMarket& market = markets_[hour];
    CriticalSectionGuard guard(&market.lock);
    if (market.status == MARKET_CLOSED) return ENGINE_MARKET_CLOSED;

    const OfferIndexEntry* entry = market.offerIndex.find(offerId);
    if (!entry) return ENGINE_OFFER_NOT_FOUND;
    if (entry->ownerTraderId != traderId) return ENGINE_UNAUTHORIZED;

    OfferHeap& orderBook = entry->side == OFFER_BUY ? market.buyOrders : market.sellOrders;
    return orderBook.removeAt(entry->heapIndex, removed) ? ENGINE_OK : ENGINE_OFFER_NOT_FOUND;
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

HourStatistics MarketEngine::calculateStatistics(const DynamicArray<Transaction>& transactions) {
    HourStatistics statistics = {};
    uint64_t weightedSum = 0; /* ne prekoracuje zbog MAX_PRICE_CENTS i MAX_QUANTITY_KWH */
    for (size_t i = 0; i < transactions.size(); ++i) {
        statistics.totalQuantity += transactions[i].quantity;
        weightedSum += transactions[i].priceCents * transactions[i].quantity;
    }
    if (statistics.totalQuantity != 0) {
        statistics.averagePriceCents =
            (weightedSum + statistics.totalQuantity / 2) / statistics.totalQuantity;
    }
    return statistics;
}

EngineResult MarketEngine::closeHour(unsigned int hour, DynamicArray<Offer>* expired,
    HourStatistics* statistics) {
    if (hour >= HOUR_COUNT) return ENGINE_INVALID_HOUR;

    HourMarket& market = markets_[hour];
    CriticalSectionGuard guard(&market.lock);
    if (market.status == MARKET_CLOSED) return ENGINE_MARKET_CLOSED;
    market.status = MARKET_CLOSED;
    if (statistics) *statistics = calculateStatistics(market.transactionLog);

    EngineResult result = ENGINE_OK;
    if (expired) {
        const size_t count = market.buyOrders.size() + market.sellOrders.size();
        if (expired->reserve(expired->size() + count)) {
            for (size_t i = 0; i < market.buyOrders.size(); ++i) expired->append(*market.buyOrders.at(i));
            for (size_t i = 0; i < market.sellOrders.size(); ++i) expired->append(*market.sellOrders.at(i));
        }
        else {
            result = ENGINE_MEMORY_ERROR;
        }
    }

    market.buyOrders.clear();
    market.sellOrders.clear();
    market.offerIndex.clear();
    return result;
}
