#pragma once
/*
 * Market.h
 * Interfejs trzisne logike (implementira Jovana, poziva Vukasin iz main-a).
 * Knjige ponuda po satu, uparivanje, povlacenje, radne niti i zatvaranje sati.
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdint.h>
#include "MarketEngine.h"

/*
 * Vremenski parametri trzista.
 * Sat h se zatvara u trenutku: pocetak rada servera + firstCloseMs + h * hourIntervalMs.
 */
struct MarketConfig {
    uint64_t firstCloseMs;   /* T_close_0: kad se zatvara sat 0, u ms od pokretanja servera */
    uint64_t hourIntervalMs; /* deltaT: razmak izmedju zatvaranja dva uzastopna sata, u ms */
};

/*
 * Kreira knjige ponuda za svih 24 sata (heap-ovi, hash tabele, TxLog, hourLock), status OPEN.
 * Parametar: cfg - vremenski parametri. Povratna vrednost: true pri uspehu.
 */
bool Market_InitAll(const MarketConfig* cfg);

/* Kopira trenutno stanje jednog sata; koristi se za dijagnostiku i jedinicne testove. */
bool Market_GetSnapshot(unsigned int hour, MarketSnapshot* snapshot);

/*
 * Oslobadja sve knjige ponuda i brave. Poziva se posle zavrsetka radnih niti i Market Closer niti.
 */
void Market_DestroyAll();

/*
 * Radna nit. Parametar: pokazivac na RingBuffer iz kog uzima zahteve.
 * Zavrsava se kada RingBuffer_Pop vrati false (gasenje).
 */
DWORD WINAPI WorkerThread(LPVOID ringBuffer);

/*
 * Nit za zatvaranje sati po rasporedu iz MarketConfig.
 * Ceka na g_shutdownEvent sa timeout-om (ne Sleep), pa se odmah zavrsava pri gasenju.
 */
DWORD WINAPI MarketCloserThread(LPVOID unused);
