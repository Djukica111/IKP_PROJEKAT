#pragma once
/*
 * DynamicArray.h
 * Dinamicki niz sa dupliranjem kapaciteta (TxLog i lokalne liste obavestenja).
 * Sablon, pa je implementacija u .h fajlu. Nije thread-safe.
 */

#include <stddef.h>
#include <new>

template <typename T>
class DynamicArray {
public:
    DynamicArray() : data_(0), size_(0), capacity_(0) {}
    ~DynamicArray() { delete[] data_; }
    DynamicArray(const DynamicArray&) = delete;
    DynamicArray& operator=(const DynamicArray&) = delete;

    /* Dodaje element na kraj. Vraca false kada nema memorije; niz tada ostaje isti. */
    bool append(const T& value) {
        if (size_ == capacity_ && !reserve(capacity_ == 0 ? 8 : capacity_ * 2)) {
            return false;
        }
        data_[size_++] = value;
        return true;
    }

    /* Obezbedjuje najmanje zadati kapacitet. Stari niz se brise tek posle uspesne alokacije. */
    bool reserve(size_t requestedCapacity) {
        if (requestedCapacity <= capacity_) return true;
        T* replacement = new (std::nothrow) T[requestedCapacity];
        if (!replacement) return false;
        for (size_t i = 0; i < size_; ++i) replacement[i] = data_[i];
        delete[] data_;
        data_ = replacement;
        capacity_ = requestedCapacity;
        return true;
    }

    /* Uklanja poslednji element, ako postoji. */
    void removeLast() { if (size_) --size_; }

    /* Prazni niz, a zadrzava kapacitet. */
    void clear() { size_ = 0; }

    size_t size() const { return size_; }
    size_t capacity() const { return capacity_; }
    bool empty() const { return size_ == 0; }

    /* Pristup elementu bez provere opsega. */
    T& operator[](size_t index) { return data_[index]; }
    const T& operator[](size_t index) const { return data_[index]; }
    T* data() { return data_; }
    const T* data() const { return data_; }

private:
    T* data_;
    size_t size_;
    size_t capacity_;
};
