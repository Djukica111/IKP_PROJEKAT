#pragma once

#include <new>
#include "Domain.h"
#include "OfferHashTable.h"

class OfferHeap {
public:
    OfferHeap() : data_(0), size_(0), capacity_(0), side_(OFFER_BUY), index_(0) {}
    ~OfferHeap() { delete[] data_; }
    OfferHeap(const OfferHeap&) = delete;
    OfferHeap& operator=(const OfferHeap&) = delete;

    void initialize(OfferSide side, OfferHashTable* index) { side_ = side; index_ = index; }
    bool empty() const { return size_ == 0; }
    size_t size() const { return size_; }
    Offer* top() { return size_ ? &data_[0] : 0; }
    const Offer* top() const { return size_ ? &data_[0] : 0; }
    Offer* at(size_t position) { return position < size_ ? &data_[position] : 0; }

    bool insert(const Offer& offer) {
        if (offer.side != side_ || !growIfNeeded()) return false;
        data_[size_] = offer;
        updateIndex(size_);
        siftUp(size_++);
        return true;
    }

    bool removeTop(Offer* removed = 0) { return removeAt(0, removed); }

    bool removeAt(size_t position, Offer* removed = 0) {
        if (position >= size_) return false;
        if (removed) *removed = data_[position];
        const uint64_t removedOfferId = data_[position].offerId;
        --size_;
        if (position != size_) {
            data_[position] = data_[size_];
            updateIndex(position);
            if (position > 0 && outranks(data_[position], data_[parent(position)])) siftUp(position);
            else siftDown(position);
        }
        if (index_) index_->remove(removedOfferId);
        return true;
    }

private:
    bool growIfNeeded() {
        if (size_ < capacity_) return true;
        const size_t nextCapacity = capacity_ == 0 ? 16 : capacity_ * 2;
        Offer* replacement = new (std::nothrow) Offer[nextCapacity];
        if (!replacement) return false;
        for (size_t i = 0; i < size_; ++i) replacement[i] = data_[i];
        delete[] data_;
        data_ = replacement;
        capacity_ = nextCapacity;
        return true;
    }

    bool outranks(const Offer& left, const Offer& right) const {
        return HasHigherPriority(left, right);
    }
    static size_t parent(size_t child) { return (child - 1) / 2; }
    static size_t leftChild(size_t parentIndex) { return parentIndex * 2 + 1; }

    void swapAt(size_t first, size_t second) {
        Offer temp = data_[first]; data_[first] = data_[second]; data_[second] = temp;
        updateIndex(first); updateIndex(second);
    }
    void updateIndex(size_t position) { if (index_) index_->updateIndex(data_[position].offerId, position); }
    void siftUp(size_t position) {
        while (position > 0 && outranks(data_[position], data_[parent(position)])) {
            const size_t parentPosition = parent(position);
            swapAt(position, parentPosition);
            position = parentPosition;
        }
    }
    void siftDown(size_t position) {
        while (leftChild(position) < size_) {
            size_t candidate = leftChild(position);
            const size_t right = candidate + 1;
            if (right < size_ && outranks(data_[right], data_[candidate])) candidate = right;
            if (!outranks(data_[candidate], data_[position])) break;
            swapAt(position, candidate);
            position = candidate;
        }
    }

    Offer* data_;
    size_t size_;
    size_t capacity_;
    OfferSide side_;
    OfferHashTable* index_;
};
