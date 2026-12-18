#include "RingBuffer.h"
#include <stdlib.h>
#include <string.h>

/*
 * Ceka na semafor `slotSemaphore` ili na dogadjaj gasenja.
 * Gasenje ima prednost: ako su oba signalizirana, WaitForMultipleObjects vraca
 * najmanji indeks, a dogadjaj gasenja je na indeksu 0.
 * Povratna vrednost: true ako je dobijeno mesto u semaforu, false pri gasenju ili gresci.
 */
static bool waitForSlot(HANDLE shutdownEvent, HANDLE slotSemaphore) {
    if (shutdownEvent == NULL) {
        return WaitForSingleObject(slotSemaphore, INFINITE) == WAIT_OBJECT_0;
    }
    HANDLE handles[2] = { shutdownEvent, slotSemaphore };
    DWORD result = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
    return result == WAIT_OBJECT_0 + 1;
}

bool RingBuffer_Init(RingBuffer* rb, int capacity, HANDLE shutdownEvent) {
    memset(rb, 0, sizeof(*rb));
    if (capacity <= 0) {
        return false;
    }

    rb->slots = (Request*)malloc(sizeof(Request) * (size_t)capacity);
    rb->emptySlots = CreateSemaphoreW(NULL, capacity, capacity, NULL);
    rb->filledSlots = CreateSemaphoreW(NULL, 0, capacity, NULL);
    if (rb->slots == NULL || rb->emptySlots == NULL || rb->filledSlots == NULL) {
        free(rb->slots);
        if (rb->emptySlots) CloseHandle(rb->emptySlots);
        if (rb->filledSlots) CloseHandle(rb->filledSlots);
        memset(rb, 0, sizeof(*rb));
        return false;
    }

    InitializeCriticalSection(&rb->lock);
    rb->capacity = capacity;
    rb->shutdownEvent = shutdownEvent;
    return true;
}

void RingBuffer_Destroy(RingBuffer* rb) {
    if (rb->slots == NULL) {
        return; /* nije inicijalizovan ili je vec unisten */
    }
    DeleteCriticalSection(&rb->lock);
    CloseHandle(rb->emptySlots);
    CloseHandle(rb->filledSlots);
    free(rb->slots);
    memset(rb, 0, sizeof(*rb));
}

bool RingBuffer_Push(RingBuffer* rb, const Request* r) {
    if (!waitForSlot(rb->shutdownEvent, rb->emptySlots)) {
        return false;
    }

    EnterCriticalSection(&rb->lock);
    rb->slots[rb->tail] = *r;
    rb->tail = (rb->tail + 1) % rb->capacity;
    rb->count++;
    LeaveCriticalSection(&rb->lock);

    ReleaseSemaphore(rb->filledSlots, 1, NULL);
    return true;
}

bool RingBuffer_Pop(RingBuffer* rb, Request* out) {
    if (!waitForSlot(rb->shutdownEvent, rb->filledSlots)) {
        return false;
    }

    EnterCriticalSection(&rb->lock);
    *out = rb->slots[rb->head];
    rb->head = (rb->head + 1) % rb->capacity;
    rb->count--;
    LeaveCriticalSection(&rb->lock);

    ReleaseSemaphore(rb->emptySlots, 1, NULL);
    return true;
}

int RingBuffer_Count(RingBuffer* rb) {
    EnterCriticalSection(&rb->lock);
    int count = rb->count;
    LeaveCriticalSection(&rb->lock);
    return count;
}
