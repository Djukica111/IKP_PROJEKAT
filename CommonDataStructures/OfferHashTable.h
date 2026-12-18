#pragma once

#include <stdint.h>
#include <stddef.h>
#include <new>
#include "Domain.h"

struct OfferIndexEntry {
    uint64_t offerId;
    uint64_t ownerTraderId;
    size_t heapIndex;
    OfferSide side;
};

class OfferHashTable {
public:
    explicit OfferHashTable(size_t bucketCount = 257) : bucketCount_(bucketCount), buckets_(0), size_(0) {
        buckets_ = new (std::nothrow) Node*[bucketCount_]();
    }

    ~OfferHashTable() { clear(); delete[] buckets_; }
    OfferHashTable(const OfferHashTable&) = delete;
    OfferHashTable& operator=(const OfferHashTable&) = delete;

    bool insert(const Offer& offer, size_t heapIndex) {
        if (!buckets_ || find(offer.offerId)) return false;
        const size_t bucket = hash(offer.offerId);
        Node* node = new (std::nothrow) Node;
        if (!node) return false;
        node->entry.offerId = offer.offerId;
        node->entry.ownerTraderId = offer.traderId;
        node->entry.heapIndex = heapIndex;
        node->entry.side = offer.side;
        node->next = buckets_[bucket];
        buckets_[bucket] = node;
        ++size_;
        return true;
    }

    OfferIndexEntry* find(uint64_t offerId) {
        if (!buckets_) return 0;
        for (Node* node = buckets_[hash(offerId)]; node; node = node->next) {
            if (node->entry.offerId == offerId) return &node->entry;
        }
        return 0;
    }

    const OfferIndexEntry* find(uint64_t offerId) const {
        return const_cast<OfferHashTable*>(this)->find(offerId);
    }

    bool updateIndex(uint64_t offerId, size_t heapIndex) {
        OfferIndexEntry* entry = find(offerId);
        if (!entry) return false;
        entry->heapIndex = heapIndex;
        return true;
    }

    bool remove(uint64_t offerId) {
        if (!buckets_) return false;
        Node** current = &buckets_[hash(offerId)];
        while (*current) {
            if ((*current)->entry.offerId == offerId) {
                Node* erased = *current;
                *current = erased->next;
                delete erased;
                --size_;
                return true;
            }
            current = &((*current)->next);
        }
        return false;
    }

    void clear() {
        if (!buckets_) return;
        for (size_t i = 0; i < bucketCount_; ++i) {
            Node* node = buckets_[i];
            while (node) {
                Node* next = node->next;
                delete node;
                node = next;
            }
            buckets_[i] = 0;
        }
        size_ = 0;
    }

    size_t size() const { return size_; }

private:
    struct Node { OfferIndexEntry entry; Node* next; };
    size_t hash(uint64_t offerId) const { return static_cast<size_t>(offerId % bucketCount_); }

    size_t bucketCount_;
    Node** buckets_;
    size_t size_;
};
