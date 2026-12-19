#pragma once
/*
 * MarketEngine.h
 * Knjige ponuda za 24 sata narednog dana: prijem, uparivanje, povlacenje i zatvaranje sata.
 * Svaki sat ima svoju kriticnu sekciju (hourLock), pa se razliciti sati obradjuju paralelno.
 * Engine ne salje obavestenja; vraca podatke pozivaocu, koji ih salje kada je brava otpustena.
 */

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
    ENGINE_OFFER_NOT_FOUND,
    ENGINE_UNAUTHORIZED,
    ENGINE_MEMORY_ERROR
};

/* Kopija stanja jedne knjige ponuda. */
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

class MarketEngine {
public:
    static const unsigned int HOUR_COUNT = 24;

    MarketEngine();
    ~MarketEngine();
    MarketEngine(const MarketEngine&) = delete;
    MarketEngine& operator=(const MarketEngine&) = delete;

    /*
     * Dodaje ponudu i odmah je uparuje. Nove transakcije se dodaju u newTransactions (moze 0).
     * Ako je offer.sequenceNumber 0, engine dodeljuje sledeci redni broj.
     * ENGINE_OK znaci da je ponuda prihvacena, cak i kada je potpuno ispunjena.
     */
    EngineResult submitOffer(Offer offer, DynamicArray<Transaction>* newTransactions = 0);

    /*
     * Povlaci preostalu kolicinu ponude; izvrsene transakcije ostaju u evidenciji.
     * Provere idu redom: sat otvoren, ponuda postoji, traderId je vlasnik.
     * Povucena ponuda se kopira u removed (moze 0).
     */
    EngineResult cancelOffer(unsigned int hour, uint64_t offerId, uint64_t traderId, Offer* removed = 0);

    /* Kopira konzistentno stanje jedne knjige ponuda. */
    EngineResult getSnapshot(unsigned int hour, MarketSnapshot* snapshot) const;

    /* Kopira jednu transakciju iz evidencije sata. Vraca false ako ne postoji. */
    bool getTransaction(unsigned int hour, size_t index, Transaction* transaction) const;

    /*
     * Zatvara sat: postavlja CLOSED, racuna statistiku i prazni knjigu ponuda.
     * Neispunjene ponude se dodaju u expired, a statistika upisuje u statistics (oba mogu biti 0).
     * ENGINE_MEMORY_ERROR: sat je zatvoren i statistika je ispravna, ali lista expired nije popunjena.
     * ENGINE_MARKET_CLOSED: sat je vec bio zatvoren.
     */
    EngineResult closeHour(unsigned int hour, DynamicArray<Offer>* expired = 0,
        HourStatistics* statistics = 0);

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
    static HourStatistics calculateStatistics(const DynamicArray<Transaction>& transactions);
    void matchOrders(HourMarket& market, DynamicArray<Transaction>* newTransactions);

    HourMarket markets_[HOUR_COUNT];
    volatile LONGLONG nextSequence_;
    volatile LONGLONG nextTransactionId_;
};
