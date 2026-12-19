#include "FifoQueue.h"
#include <stdlib.h>
#include <string.h>

/* Zaglavlje cvora; bajtovi poruke su odmah iza njega, u istoj alokaciji. */
struct FifoNode {
    FifoNode* next;
    size_t length;
};

static uint8_t* nodeData(FifoNode* node) {
    return reinterpret_cast<uint8_t*>(node + 1);
}

void FifoQueue_Init(FifoQueue* q) {
    q->head = 0;
    q->tail = 0;
    q->count = 0;
}

bool FifoQueue_Enqueue(FifoQueue* q, const uint8_t* data, size_t length) {
    if (!data || length == 0 || length > INT32_MAX) return false;

    FifoNode* node = static_cast<FifoNode*>(malloc(sizeof(FifoNode) + length));
    if (!node) return false;
    node->next = 0;
    node->length = length;
    memcpy(nodeData(node), data, length);

    if (q->tail) q->tail->next = node;
    else q->head = node;
    q->tail = node;
    ++q->count;
    return true;
}

int FifoQueue_Dequeue(FifoQueue* q, uint8_t* buffer, size_t bufferSize) {
    FifoNode* node = q->head;
    if (!node) return FIFO_EMPTY;
    if (!buffer || node->length > bufferSize) return FIFO_BUFFER_TOO_SMALL;

    const int length = static_cast<int>(node->length);
    memcpy(buffer, nodeData(node), node->length);
    q->head = node->next;
    if (!q->head) q->tail = 0;
    --q->count;
    free(node);
    return length;
}

size_t FifoQueue_Count(const FifoQueue* q) {
    return q->count;
}

void FifoQueue_Clear(FifoQueue* q) {
    FifoNode* node = q->head;
    while (node) {
        FifoNode* next = node->next;
        free(node);
        node = next;
    }
    FifoQueue_Init(q);
}
