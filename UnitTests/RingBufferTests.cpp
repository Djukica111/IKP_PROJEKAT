#include "RingBufferTests.h"
#include "TestFramework.h"
#include "RingBuffer.h"
#include <stdlib.h>

/* Pravi zahtev sa datim seq_num (ostala polja su izvedena iz njega radi provere). */
static Request makeRequest(uint64_t seq) {
    Request r = {};
    r.msg_type = 0x02;
    r.hour = (uint8_t)(seq % 24);
    r.trader_id = (uint32_t)(seq * 7);
    r.seq_num = seq;
    r.price_cents = seq * 3;
    return r;
}

/* ---------------- Jedna nit ---------------- */

static void testInitAndOrder() {
    TEST_SECTION("RingBuffer: init, redosled (FIFO), prelaz preko kraja niza");
    RingBuffer rb;
    TEST_CHECK(!RingBuffer_Init(&rb, 0, NULL));
    TEST_CHECK(RingBuffer_Init(&rb, 4, NULL));
    TEST_CHECK(RingBuffer_Count(&rb) == 0);

    /* 3 kruga po 3 elementa: head i tail prelaze preko kraja niza od 4 mesta. */
    bool orderOk = true;
    uint64_t next = 1;
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 3; i++) {
            Request r = makeRequest(next + i);
            TEST_CHECK(RingBuffer_Push(&rb, &r));
        }
        TEST_CHECK(RingBuffer_Count(&rb) == 3);
        for (int i = 0; i < 3; i++) {
            Request out = {};
            TEST_CHECK(RingBuffer_Pop(&rb, &out));
            if (out.seq_num != next + i || out.price_cents != (next + i) * 3) orderOk = false;
        }
        next += 3;
    }
    TEST_CHECK(orderOk);
    TEST_CHECK(RingBuffer_Count(&rb) == 0);

    RingBuffer_Destroy(&rb);
    TEST_CHECK(rb.slots == NULL);
    RingBuffer_Destroy(&rb); /* drugi poziv ne sme da pukne */
}

/* ---------------- Pun i prazan bafer ---------------- */

struct BlockingArgs {
    RingBuffer* rb;
    Request     req;
    volatile LONG result; /* -1 = jos ceka, 0 = vratio false, 1 = vratio true */
};

static DWORD WINAPI pushThread(LPVOID p) {
    BlockingArgs* a = (BlockingArgs*)p;
    InterlockedExchange(&a->result, RingBuffer_Push(a->rb, &a->req) ? 1 : 0);
    return 0;
}

static DWORD WINAPI popThread(LPVOID p) {
    BlockingArgs* a = (BlockingArgs*)p;
    InterlockedExchange(&a->result, RingBuffer_Pop(a->rb, &a->req) ? 1 : 0);
    return 0;
}

static void testFullBufferBlocks() {
    TEST_SECTION("RingBuffer: Push na pun bafer ceka dok se ne oslobodi mesto");
    RingBuffer rb;
    TEST_CHECK(RingBuffer_Init(&rb, 2, NULL));
    Request r1 = makeRequest(1), r2 = makeRequest(2);
    RingBuffer_Push(&rb, &r1);
    RingBuffer_Push(&rb, &r2);

    BlockingArgs args = { &rb, makeRequest(3), -1 };
    HANDLE t = CreateThread(NULL, 0, pushThread, &args, 0, NULL);
    TEST_CHECK(t != NULL);
    TEST_CHECK(WaitForSingleObject(t, 150) == WAIT_TIMEOUT); /* blokiran */
    TEST_CHECK(args.result == -1 && RingBuffer_Count(&rb) == 2);

    Request out = {};
    TEST_CHECK(RingBuffer_Pop(&rb, &out) && out.seq_num == 1);
    TEST_CHECK(WaitForSingleObject(t, 2000) == WAIT_OBJECT_0); /* odblokiran */
    TEST_CHECK(args.result == 1);
    TEST_CHECK(RingBuffer_Pop(&rb, &out) && out.seq_num == 2);
    TEST_CHECK(RingBuffer_Pop(&rb, &out) && out.seq_num == 3);
    CloseHandle(t);
    RingBuffer_Destroy(&rb);
}

static void testShutdownWakesWaiters() {
    TEST_SECTION("RingBuffer: gasenje budi niti koje cekaju (prazan i pun bafer)");
    HANDLE shutdown = CreateEventW(NULL, TRUE, FALSE, NULL);
    RingBuffer rb;
    TEST_CHECK(RingBuffer_Init(&rb, 1, shutdown));

    /* Pop na prazan bafer ceka. */
    BlockingArgs popArgs = { &rb, {}, -1 };
    HANDLE tPop = CreateThread(NULL, 0, popThread, &popArgs, 0, NULL);
    TEST_CHECK(WaitForSingleObject(tPop, 150) == WAIT_TIMEOUT);

    SetEvent(shutdown);
    TEST_CHECK(WaitForSingleObject(tPop, 2000) == WAIT_OBJECT_0);
    TEST_CHECK(popArgs.result == 0);

    /* Posle gasenja i Push i Pop odmah vracaju false. */
    Request r = makeRequest(1), out = {};
    TEST_CHECK(!RingBuffer_Push(&rb, &r));
    TEST_CHECK(!RingBuffer_Pop(&rb, &out));

    /* Pun bafer + gasenje: Push koji ceka se budi sa false. */
    ResetEvent(shutdown);
    TEST_CHECK(RingBuffer_Push(&rb, &r));
    BlockingArgs pushArgs = { &rb, makeRequest(2), -1 };
    HANDLE tPush = CreateThread(NULL, 0, pushThread, &pushArgs, 0, NULL);
    TEST_CHECK(WaitForSingleObject(tPush, 150) == WAIT_TIMEOUT);
    SetEvent(shutdown);
    TEST_CHECK(WaitForSingleObject(tPush, 2000) == WAIT_OBJECT_0);
    TEST_CHECK(pushArgs.result == 0);

    CloseHandle(tPop);
    CloseHandle(tPush);
    RingBuffer_Destroy(&rb);
    CloseHandle(shutdown);
}

/* ---------------- 4 proizvodjaca + 4 potrosaca ---------------- */

#define MT_PRODUCERS     4
#define MT_CONSUMERS     4
#define MT_PER_PRODUCER  25000
#define MT_TOTAL         (MT_PRODUCERS * MT_PER_PRODUCER)
#define MT_POISON_TYPE   0xFF

struct MtShared {
    RingBuffer    rb;
    volatile LONG seen[MT_TOTAL]; /* koliko puta je primljen zahtev sa datim seq_num */
    volatile LONG corrupted;      /* zahtevi cija polja ne odgovaraju seq_num */
};

struct ProducerArgs {
    MtShared* shared;
    int       id;
};

static DWORD WINAPI producerThread(LPVOID p) {
    ProducerArgs* a = (ProducerArgs*)p;
    for (int i = 0; i < MT_PER_PRODUCER; i++) {
        Request r = makeRequest((uint64_t)a->id * MT_PER_PRODUCER + i);
        RingBuffer_Push(&a->shared->rb, &r);
    }
    return 0;
}

static DWORD WINAPI consumerThread(LPVOID p) {
    MtShared* s = (MtShared*)p;
    Request r;
    while (RingBuffer_Pop(&s->rb, &r)) {
        if (r.msg_type == MT_POISON_TYPE) {
            break;
        }
        Request expected = makeRequest(r.seq_num);
        if (r.seq_num >= MT_TOTAL || r.trader_id != expected.trader_id ||
            r.price_cents != expected.price_cents || r.hour != expected.hour) {
            InterlockedIncrement(&s->corrupted);
            continue;
        }
        InterlockedIncrement(&s->seen[r.seq_num]);
    }
    return 0;
}

static void testProducersConsumers() {
    TEST_SECTION("RingBuffer: 4 proizvodjaca + 4 potrosaca, 100.000 zahteva");
    MtShared* s = (MtShared*)calloc(1, sizeof(MtShared));
    TEST_CHECK(s != NULL);
    if (s == NULL) return;
    TEST_CHECK(RingBuffer_Init(&s->rb, 64, NULL)); /* mali bafer => cesto pun i prazan */

    HANDLE consumers[MT_CONSUMERS];
    HANDLE producers[MT_PRODUCERS];
    ProducerArgs pargs[MT_PRODUCERS];
    for (int i = 0; i < MT_CONSUMERS; i++) {
        consumers[i] = CreateThread(NULL, 0, consumerThread, s, 0, NULL);
    }
    for (int i = 0; i < MT_PRODUCERS; i++) {
        pargs[i].shared = s;
        pargs[i].id = i;
        producers[i] = CreateThread(NULL, 0, producerThread, &pargs[i], 0, NULL);
    }

    TEST_CHECK(WaitForMultipleObjects(MT_PRODUCERS, producers, TRUE, 30000) == WAIT_OBJECT_0);
    /* Po jedan "poison" zahtev za svakog potrosaca - signal za kraj. */
    for (int i = 0; i < MT_CONSUMERS; i++) {
        Request poison = {};
        poison.msg_type = MT_POISON_TYPE;
        RingBuffer_Push(&s->rb, &poison);
    }
    TEST_CHECK(WaitForMultipleObjects(MT_CONSUMERS, consumers, TRUE, 30000) == WAIT_OBJECT_0);

    int lost = 0, duplicated = 0;
    for (int i = 0; i < MT_TOTAL; i++) {
        if (s->seen[i] == 0) lost++;
        if (s->seen[i] > 1) duplicated++;
    }
    TEST_CHECK(lost == 0);
    TEST_CHECK(duplicated == 0);
    TEST_CHECK(s->corrupted == 0);
    TEST_CHECK(RingBuffer_Count(&s->rb) == 0);
    if (lost || duplicated || s->corrupted) {
        printf("  izgubljeno=%d duplirano=%d osteceno=%ld\n", lost, duplicated, s->corrupted);
    }

    for (int i = 0; i < MT_PRODUCERS; i++) CloseHandle(producers[i]);
    for (int i = 0; i < MT_CONSUMERS; i++) CloseHandle(consumers[i]);
    RingBuffer_Destroy(&s->rb);
    free(s);
}

void runRingBufferTests() {
    testInitAndOrder();
    testFullBufferBlocks();
    testShutdownWakesWaiters();
    testProducersConsumers();
}
