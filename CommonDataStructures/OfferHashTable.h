#pragma once
/*
 * OfferHashTable.h
 * Hash tabela sa ulancavanjem: offer_id -> pozicija ponude u heap-u.
 * Svaki sat ima svoju tabelu. Nije thread-safe: stiti je hourLock tog sata.
 */

#include <stdint.h>
#include <stddef.h>
#include "Domain.h"

/* Jedan zapis indeksa. Strana odredjuje u kom heap-u (BUY ili SELL) vazi heapIndex. */
struct OfferIndexEntry {
    uint64_t offerId;
    uint64_t ownerTraderId;
    size_t heapIndex;
    OfferSide side;
};

class OfferHashTable {
public:
    /* Alocira niz lanaca. Ako alokacija ne uspe, svaki insert vraca false. */
    explicit OfferHashTable(size_t bucketCount = 257);
    /* Oslobadja sve cvorove i niz lanaca. */
    ~OfferHashTable();
    OfferHashTable(const OfferHashTable&) = delete;
    OfferHashTable& operator=(const OfferHashTable&) = delete;

    /* Dodaje ponudu. Vraca false ako offer_id vec postoji ili nema memorije. O(1) prosecno. */
    bool insert(const Offer& offer, size_t heapIndex);

    /* Vraca zapis za offer_id ili 0 ako ne postoji. Pokazivac vazi do uklanjanja zapisa. */
    OfferIndexEntry* find(uint64_t offerId);
    const OfferIndexEntry* find(uint64_t offerId) const;

    /* Menja poziciju ponude u heap-u. Vraca false ako ponuda ne postoji. */
    bool updateIndex(uint64_t offerId, size_t heapIndex);

    /* Brise ponudu iz tabele. Vraca false ako ne postoji. */
    bool remove(uint64_t offerId);

    /* Brise sve ponude i oslobadja cvorove; tabela ostaje upotrebljiva. */
    void clear();

    /* Broj ponuda u tabeli. */
    size_t size() const { return size_; }

private:
    struct Node {
        OfferIndexEntry entry;
        Node* next;
    };

    size_t hash(uint64_t offerId) const;

    size_t bucketCount_;
    Node** buckets_;
    size_t size_;
};
