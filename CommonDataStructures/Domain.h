#pragma once
/*
 * Domain.h
 * Osnovni tipovi trzista: ponuda, transakcija, statistika sata i pravilo prioriteta.
 * Cene su u centima, kolicine u kWh.
 */

#include <stdint.h>

/*
 * Najveca dozvoljena cena (10.000 EUR/MWh) i kolicina (1.000 MWh) jedne ponude.
 * Proizvod p*q je najvise 10^12, pa zbir za prosecnu cenu staje u uint64_t
 * za vise od 18 miliona transakcija u jednom satu.
 */
const uint64_t MAX_PRICE_CENTS = 1000000;
const uint64_t MAX_QUANTITY_KWH = 1000000;

enum OfferSide {
    OFFER_BUY = 0,
    OFFER_SELL = 1
};

enum MarketStatus {
    MARKET_OPEN = 0,
    MARKET_CLOSED = 1
};

/* Aktivna ponuda u knjizi jednog sata. */
struct Offer {
    uint64_t offerId;
    uint64_t traderId;
    uint64_t sequenceNumber;
    uint64_t priceCents;
    uint64_t remainingQuantity;
    uint64_t clientTimestampUs;  /* iz SUBMIT_OFFER; vraca se u TRADE_EXEC radi merenja latencije */
    unsigned int hour;
    OfferSide side;
};

/* Izvrsena transakcija, sa svim podacima potrebnim za TRADE_EXEC obe strane. */
struct Transaction {
    uint64_t transactionId;      /* jedinstven za ceo server */
    uint64_t buyOfferId;
    uint64_t sellOfferId;
    uint64_t buyerTraderId;
    uint64_t sellerTraderId;
    uint64_t quantity;
    uint64_t priceCents;
    uint64_t buyRemaining;       /* preostala kolicina posle ove transakcije */
    uint64_t sellRemaining;
    uint64_t buyTimestampUs;
    uint64_t sellTimestampUs;
    unsigned int hour;
    bool buyerIsTaker;           /* true ako BUY ponuda ima veci seq_num */
};

/* Zbirna statistika zatvorenog sata (HOUR_RESULT). */
struct HourStatistics {
    uint64_t totalQuantity;
    uint64_t averagePriceCents;  /* ponderisan prosek zaokruzen na najblizi cent; 0 bez transakcija */
};

/* Vraca true ako left ima prednost nad right (iste strane): bolja cena, pa manji seq_num. */
inline bool HasHigherPriority(const Offer& left, const Offer& right) {
    if (left.side == OFFER_BUY) {
        return left.priceCents > right.priceCents ||
            (left.priceCents == right.priceCents && left.sequenceNumber < right.sequenceNumber);
    }
    return left.priceCents < right.priceCents ||
        (left.priceCents == right.priceCents && left.sequenceNumber < right.sequenceNumber);
}
