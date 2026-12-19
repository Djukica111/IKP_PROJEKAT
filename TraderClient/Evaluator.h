#pragma once
/*
 * Evaluator.h
 * Provera bilansa po satu (poglavlje 5.3): zbir BUY = zbir SELL = total_qty_kwh iz HOUR_RESULT.
 *
 * Klijentske niti prijavljuju svaku primljenu TRADE_EXEC i HOUR_RESULT poruku (thread-safe).
 * Provera ima smisla tek kada su SVE poruke stigle: TRADE_EXEC moze stici i posle HOUR_RESULT.
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdint.h>
#include "Protocol.h"

/* Zbirni podaci za jedan sat. */
struct HourBalance {
    uint64_t buyQty;
    uint64_t sellQty;
    uint64_t reportedQty;
    uint64_t reportedAvgCents;
    bool resultReceived;
    bool resultsDiffer;   /* dva klijenta su dobila razlicit HOUR_RESULT za isti sat */
};

struct Evaluator {
    CRITICAL_SECTION lock;
    HourBalance hours[PROTOCOL_HOURS_PER_DAY];
};

/* Priprema evaluator (brojaci na 0, kreira bravu). */
void Evaluator_Init(Evaluator* ev);

/* Oslobadja bravu. */
void Evaluator_Destroy(Evaluator* ev);

/* Dodaje kolicinu iz TRADE_EXEC poruke na stranu BUY ili SELL njenog sata. */
void Evaluator_OnTradeExec(Evaluator* ev, const TradeExecMsg* m);

/* Belezi HOUR_RESULT. Svi klijenti dobijaju istu poruku, pa se ponovljene samo uporedjuju. */
void Evaluator_OnHourResult(Evaluator* ev, const HourResultMsg* m);

/*
 * Proverava jedan sat. Vraca true ako je HOUR_RESULT stigao, isti je kod svih klijenata i
 * buyQty == sellQty == reportedQty. Podatke sata kopira u balance (moze 0).
 */
bool Evaluator_CheckHour(Evaluator* ev, unsigned int hour, HourBalance* balance);

/* Ispisuje tabelu za sva 24 sata i vraca broj sati u kojima se bilans ne slaze. */
int Evaluator_PrintReport(Evaluator* ev);
