#pragma once
/*
 * FifoQueue.h
 * FIFO red poruka kao jednostruko ulancana lista sa pokazivacima head i tail.
 * Koristi se kao OutboxQueue: svaki trgovac ima svoj red serijalizovanih poruka za slanje.
 *
 * Red cuva svoju kopiju bajtova poruke, pa pozivalac odmah moze ponovo da koristi svoj bafer.
 * Nije thread-safe: stiti ga outboxLock trgovca kome red pripada.
 */

#include <stddef.h>
#include <stdint.h>

struct FifoNode;

struct FifoQueue {
    FifoNode* head;  /* najstarija poruka, prva za preuzimanje */
    FifoNode* tail;  /* najnovija poruka */
    size_t count;
};

/* Povratne vrednosti FifoQueue_Dequeue kada nijedna poruka nije preuzeta. */
#define FIFO_EMPTY             0
#define FIFO_BUFFER_TOO_SMALL -1

/* Priprema prazan red. Ne alocira memoriju. */
void FifoQueue_Init(FifoQueue* q);

/*
 * Dodaje kopiju poruke na kraj reda. O(1).
 * Parametri: data - bajtovi poruke, length - duzina (1..INT32_MAX).
 * Povratna vrednost: false za neispravne parametre ili kada nema memorije; red tada ostaje isti.
 */
bool FifoQueue_Enqueue(FifoQueue* q, const uint8_t* data, size_t length);

/*
 * Preuzima najstariju poruku: kopira je u buffer i oslobadja njen cvor. O(1).
 * Povratna vrednost: duzina poruke u bajtovima, FIFO_EMPTY ako je red prazan ili
 * FIFO_BUFFER_TOO_SMALL ako poruka ne staje u buffer (poruka tada ostaje u redu).
 */
int FifoQueue_Dequeue(FifoQueue* q, uint8_t* buffer, size_t bufferSize);

/* Broj poruka u redu. O(1). */
size_t FifoQueue_Count(const FifoQueue* q);

/* Oslobadja sve poruke; red ostaje upotrebljiv. O(n). Poziva se i pri prekidu veze i gasenju. */
void FifoQueue_Clear(FifoQueue* q);
