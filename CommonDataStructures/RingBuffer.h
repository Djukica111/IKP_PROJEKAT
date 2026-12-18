#pragma once
/*
 * RingBuffer.h
 * Kruzni bafer dolaznih zahteva (Request) fiksnog kapaciteta, bezbedan za vise
 * proizvodjaca i potrosaca. Zastita: kriticna sekcija + par semafora
 * (emptySlots, filledSlots). Push i Pop cekaju i na dogadjaj za gasenje, pa se
 * pri gasenju servera nijedna nit ne zaglavi u cekanju.
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "Types.h"

/* Podrazumevani kapacitet ulaznog bafera servera. */
#define RING_BUFFER_DEFAULT_CAPACITY 4096

struct RingBuffer {
    Request*         slots;         /* niz od `capacity` elemenata */
    int              capacity;
    int              head;          /* indeks sledeceg elementa za Pop */
    int              tail;          /* indeks sledeceg slobodnog mesta za Push */
    int              count;         /* broj elemenata u baferu */
    CRITICAL_SECTION lock;          /* stiti head, tail, count i slots */
    HANDLE           emptySlots;    /* semafor: broj slobodnih mesta */
    HANDLE           filledSlots;   /* semafor: broj zauzetih mesta */
    HANDLE           shutdownEvent; /* manual-reset dogadjaj gasenja (ne poseduje ga bafer) */
};

/*
 * Inicijalizuje bafer.
 * Parametri: rb - bafer; capacity - broj mesta (> 0);
 *            shutdownEvent - manual-reset dogadjaj; kad se postavi, Push i Pop vracaju false.
 *            Moze biti NULL (npr. u testovima) - tada Push/Pop cekaju bez mogucnosti prekida.
 * Povratna vrednost: true ako su memorija, brava i semafori uspesno kreirani.
 */
bool RingBuffer_Init(RingBuffer* rb, int capacity, HANDLE shutdownEvent);

/*
 * Oslobadja memoriju, bravu i semafore. Poziva se tek kad nijedna nit vise ne koristi bafer.
 */
void RingBuffer_Destroy(RingBuffer* rb);

/*
 * Ubacuje zahtev; ako je bafer pun, ceka na slobodno mesto.
 * Povratna vrednost: true ako je zahtev ubacen, false ako je signalizirano gasenje.
 */
bool RingBuffer_Push(RingBuffer* rb, const Request* r);

/*
 * Preuzima najstariji zahtev; ako je bafer prazan, ceka.
 * Parametar: out - izlaz, preuzeti zahtev.
 * Povratna vrednost: true ako je zahtev preuzet, false ako je signalizirano gasenje.
 */
bool RingBuffer_Pop(RingBuffer* rb, Request* out);

/*
 * Vraca trenutni broj zahteva u baferu (za dijagnostiku i testove).
 */
int RingBuffer_Count(RingBuffer* rb);
