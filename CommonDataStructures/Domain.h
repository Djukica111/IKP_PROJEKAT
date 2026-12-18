#pragma once

#include <stdint.h>

enum OfferSide {
    OFFER_BUY = 0,
    OFFER_SELL = 1
};

enum MarketStatus {
    MARKET_OPEN = 0,
    MARKET_CLOSED = 1
};

struct Offer {
    uint64_t offerId;
    uint64_t traderId;
    uint64_t sequenceNumber;
    uint64_t priceCents;
    uint64_t remainingQuantity;
    unsigned int hour;
    OfferSide side;
};

struct Transaction {
    uint64_t buyOfferId;
    uint64_t sellOfferId;
    uint64_t buyerTraderId;
    uint64_t sellerTraderId;
    uint64_t quantity;
    uint64_t priceCents;
    unsigned int hour;
};

inline bool HasHigherPriority(const Offer& left, const Offer& right) {
    if (left.side == OFFER_BUY) {
        return left.priceCents > right.priceCents ||
            (left.priceCents == right.priceCents && left.sequenceNumber < right.sequenceNumber);
    }
    return left.priceCents < right.priceCents ||
        (left.priceCents == right.priceCents && left.sequenceNumber < right.sequenceNumber);
}
