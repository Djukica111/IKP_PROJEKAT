#include "FifoQueueTests.h"
#include "TestFramework.h"
#include "FifoQueue.h"
#include <string.h>

static void testEmptyQueue() {
    FifoQueue q;
    uint8_t buffer[8];
    FifoQueue_Init(&q);
    TEST_CHECK(FifoQueue_Count(&q) == 0);
    TEST_CHECK(FifoQueue_Dequeue(&q, buffer, sizeof(buffer)) == FIFO_EMPTY);
    FifoQueue_Clear(&q); /* Clear praznog reda je dozvoljen */
    TEST_CHECK(q.head == 0 && q.tail == 0 && FifoQueue_Count(&q) == 0);
}

/* Poruke duzine 1..56 B (najveci okvir protokola), svaka popunjena svojim rednim brojem. */
static void testOrderAndContent() {
    const int total = 10000;
    FifoQueue q;
    uint8_t message[56];
    uint8_t buffer[56];
    FifoQueue_Init(&q);

    bool ok = true;
    for (int i = 0; i < total; ++i) {
        memset(message, i % 251, sizeof(message));
        ok = ok && FifoQueue_Enqueue(&q, message, 1 + i % 56);
    }
    memset(message, 0xFF, sizeof(message)); /* red mora da ima svoju kopiju */
    TEST_CHECK(ok);
    TEST_CHECK(FifoQueue_Count(&q) == static_cast<size_t>(total));

    for (int i = 0; i < total && ok; ++i) {
        const int length = FifoQueue_Dequeue(&q, buffer, sizeof(buffer));
        ok = length == 1 + i % 56;
        for (int j = 0; j < length && ok; ++j) ok = buffer[j] == i % 251;
    }
    TEST_CHECK(ok);
    TEST_CHECK(FifoQueue_Count(&q) == 0 && q.head == 0 && q.tail == 0);
}

/* Red se vise puta isprazni do kraja, pa tail mora ispravno da se vrati na 0. */
static void testInterleaved() {
    FifoQueue q;
    uint8_t value = 0;
    uint8_t expected = 0;
    uint8_t out = 0;
    FifoQueue_Init(&q);
    bool ok = true;
    for (int round = 0; round < 100; ++round) {
        const int batch = 1 + round % 5;
        for (int i = 0; i < batch; ++i, ++value) ok = ok && FifoQueue_Enqueue(&q, &value, 1);
        for (int i = 0; i < batch; ++i, ++expected) {
            ok = ok && FifoQueue_Dequeue(&q, &out, 1) == 1 && out == expected;
        }
        ok = ok && FifoQueue_Dequeue(&q, &out, 1) == FIFO_EMPTY;
    }
    TEST_CHECK(ok);
    FifoQueue_Clear(&q);
}

static void testClearAndReuse() {
    FifoQueue q;
    const uint8_t message[3] = { 1, 2, 3 };
    uint8_t buffer[3] = {};
    FifoQueue_Init(&q);
    for (int i = 0; i < 100; ++i) FifoQueue_Enqueue(&q, message, sizeof(message));
    FifoQueue_Clear(&q);
    TEST_CHECK(FifoQueue_Count(&q) == 0);
    TEST_CHECK(FifoQueue_Dequeue(&q, buffer, sizeof(buffer)) == FIFO_EMPTY);

    TEST_CHECK(FifoQueue_Enqueue(&q, message, sizeof(message)));
    TEST_CHECK(FifoQueue_Dequeue(&q, buffer, sizeof(buffer)) == 3);
    TEST_CHECK(memcmp(buffer, message, sizeof(message)) == 0);
    FifoQueue_Clear(&q);
}

static void testInvalidArguments() {
    FifoQueue q;
    const uint8_t message[4] = { 9, 8, 7, 6 };
    uint8_t buffer[4] = {};
    FifoQueue_Init(&q);
    TEST_CHECK(!FifoQueue_Enqueue(&q, 0, 4));
    TEST_CHECK(!FifoQueue_Enqueue(&q, message, 0));
    TEST_CHECK(FifoQueue_Count(&q) == 0);

    /* Premali bafer ne sme da izgubi poruku. */
    TEST_CHECK(FifoQueue_Enqueue(&q, message, sizeof(message)));
    TEST_CHECK(FifoQueue_Dequeue(&q, buffer, 3) == FIFO_BUFFER_TOO_SMALL);
    TEST_CHECK(FifoQueue_Count(&q) == 1);
    TEST_CHECK(FifoQueue_Dequeue(&q, buffer, sizeof(buffer)) == 4);
    TEST_CHECK(memcmp(buffer, message, sizeof(message)) == 0);
    FifoQueue_Clear(&q);
}

void runFifoQueueTests() {
    TEST_SECTION("FifoQueue: prazan red");
    testEmptyQueue();
    TEST_SECTION("FifoQueue: redosled i sadrzaj 10.000 poruka");
    testOrderAndContent();
    testInterleaved();
    TEST_SECTION("FifoQueue: Clear i ponovna upotreba");
    testClearAndReuse();
    TEST_SECTION("FifoQueue: neispravni parametri i premali bafer");
    testInvalidArguments();
}
