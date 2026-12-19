#pragma once
/*
 * OfferHeap.h
 * Binarni heap ponuda u dinamickom nizu. Ista klasa je Max Heap za BUY (visa cena, pa manji
 * seq_num) i Min Heap za SELL (niza cena, pa manji seq_num); poredak daje HasHigherPriority.
 * Pri svakoj promeni pozicije azurira heapIndex u hash tabeli.
 * Nije thread-safe: stiti ga hourLock tog sata.
 */

#include <stddef.h>
#include "Domain.h"
#include "OfferHashTable.h"

class OfferHeap {
public:
    OfferHeap();
    /* Oslobadja niz ponuda. */
    ~OfferHeap();
    OfferHeap(const OfferHeap&) = delete;
    OfferHeap& operator=(const OfferHeap&) = delete;

    /* Postavlja stranu (BUY/SELL) i hash tabelu koju heap azurira. Poziva se pre prvog insert-a. */
    void initialize(OfferSide side, OfferHashTable* index);

    bool empty() const { return size_ == 0; }
    size_t size() const { return size_; }

    /* Najbolja ponuda ili 0 ako je heap prazan. O(1). */
    Offer* top() { return size_ ? &data_[0] : 0; }
    const Offer* top() const { return size_ ? &data_[0] : 0; }

    /* Ponuda na zadatoj poziciji niza ili 0 ako je pozicija van opsega. */
    Offer* at(size_t position) { return position < size_ ? &data_[position] : 0; }

    /*
     * Dodaje ponudu; ona vec mora biti u hash tabeli da bi joj se upisala pozicija.
     * Vraca false za pogresnu stranu ili kada nema memorije. O(log n).
     */
    bool insert(const Offer& offer);

    /* Uklanja najbolju ponudu iz heap-a i hash tabele; opciono je kopira u removed. O(log n). */
    bool removeTop(Offer* removed = 0);

    /* Uklanja ponudu sa proizvoljne pozicije iz heap-a i hash tabele. O(log n). */
    bool removeAt(size_t position, Offer* removed = 0);

    /* Prazni heap i oslobadja niz. Hash tabelu ne menja, nju prazni pozivalac. */
    void clear();

private:
    bool growIfNeeded();
    void swapAt(size_t first, size_t second);
    void updateIndex(size_t position);
    void siftUp(size_t position);
    void siftDown(size_t position);

    Offer* data_;
    size_t size_;
    size_t capacity_;
    OfferSide side_;
    OfferHashTable* index_;
};
