#include "OfferHeap.h"
#include <new>

namespace {
size_t parentOf(size_t child) { return (child - 1) / 2; }
size_t leftChildOf(size_t parent) { return parent * 2 + 1; }
}

OfferHeap::OfferHeap() : data_(0), size_(0), capacity_(0), side_(OFFER_BUY), index_(0) {}

OfferHeap::~OfferHeap() { delete[] data_; }

void OfferHeap::initialize(OfferSide side, OfferHashTable* index) {
    side_ = side;
    index_ = index;
}

bool OfferHeap::insert(const Offer& offer) {
    if (offer.side != side_ || !growIfNeeded()) return false;
    data_[size_] = offer;
    updateIndex(size_);
    siftUp(size_++);
    return true;
}

bool OfferHeap::removeTop(Offer* removed) { return removeAt(0, removed); }

bool OfferHeap::removeAt(size_t position, Offer* removed) {
    if (position >= size_) return false;
    if (removed) *removed = data_[position];
    const uint64_t removedOfferId = data_[position].offerId;
    --size_;
    if (position != size_) {
        /* Poslednji element dolazi na upraznjeno mesto i moze da ide u oba smera. */
        data_[position] = data_[size_];
        updateIndex(position);
        if (position > 0 && HasHigherPriority(data_[position], data_[parentOf(position)])) siftUp(position);
        else siftDown(position);
    }
    if (index_) index_->remove(removedOfferId);
    return true;
}

void OfferHeap::clear() {
    delete[] data_;
    data_ = 0;
    size_ = 0;
    capacity_ = 0;
}

bool OfferHeap::growIfNeeded() {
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

void OfferHeap::swapAt(size_t first, size_t second) {
    const Offer temp = data_[first];
    data_[first] = data_[second];
    data_[second] = temp;
    updateIndex(first);
    updateIndex(second);
}

void OfferHeap::updateIndex(size_t position) {
    if (index_) index_->updateIndex(data_[position].offerId, position);
}

void OfferHeap::siftUp(size_t position) {
    while (position > 0 && HasHigherPriority(data_[position], data_[parentOf(position)])) {
        const size_t parent = parentOf(position);
        swapAt(position, parent);
        position = parent;
    }
}

void OfferHeap::siftDown(size_t position) {
    while (leftChildOf(position) < size_) {
        size_t candidate = leftChildOf(position);
        const size_t right = candidate + 1;
        if (right < size_ && HasHigherPriority(data_[right], data_[candidate])) candidate = right;
        if (!HasHigherPriority(data_[candidate], data_[position])) break;
        swapAt(position, candidate);
        position = candidate;
    }
}
