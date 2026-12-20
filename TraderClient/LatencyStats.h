#pragma once
/*
 * LatencyStats.h
 * Merenje vremena od slanja ponude do obavestenja (poglavlje 5.3), u mikrosekundama.
 * Nije thread-safe: svaki trgovac ima svoje uzorke, a spajaju se kada niti zavrse.
 */

#include <stdint.h>
#include "DynamicArray.h"
#include "Protocol.h"

struct LatencyStats {
    DynamicArray<uint64_t> samples;
    bool memoryError;          /* bar jedan uzorak nije sacuvan, pa rezultat nije potpun */

    LatencyStats() : memoryError(false) {}
};

/* Zbirni rezultat; sva polja su 0 kada nema uzoraka. */
struct LatencySummary {
    size_t count;
    uint64_t minUs;
    uint64_t averageUs;        /* zaokruzeno na najblizu mikrosekundu */
    uint64_t p95Us;            /* najmanji uzorak od kog nije vece bar 95% uzoraka */
    uint64_t maxUs;
};

/* Dodaje jedan uzorak. */
void Latency_Add(LatencyStats* stats, uint64_t latencyUs);

/*
 * Ako poruka ulazi u merenje, dodaje uzorak nowUs - client_ts_us:
 *  - OFFER_ACK za prihvacenu ponudu ide u ackStats; potvrda povlacenja nema vremensku oznaku;
 *  - TRADE_EXEC ide u tradeStats samo za taker ponudu, jer je maker cekala na trzistu.
 * Parametar nowUs: Client_TimestampUs() u trenutku prijema.
 */
void Latency_OnMessage(LatencyStats* ackStats, LatencyStats* tradeStats, const MsgHeader* header,
                       const uint8_t* body, uint64_t nowUs);

/* Dodaje sve uzorke iz source u target. */
void Latency_Merge(LatencyStats* target, const LatencyStats* source);

/* Racuna zbirni rezultat. Sortira uzorke, pa se njihov redosled menja. */
LatencySummary Latency_Summarize(LatencyStats* stats);

/* Ispisuje jednu liniju rezultata u milisekundama. */
void Latency_Print(const char* name, const LatencySummary* summary);
