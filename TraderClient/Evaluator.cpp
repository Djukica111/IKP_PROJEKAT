#include "Evaluator.h"
#include <stdio.h>
#include <string.h>

void Evaluator_Init(Evaluator* ev) {
    InitializeCriticalSection(&ev->lock);
    memset(ev->hours, 0, sizeof(ev->hours));
}

void Evaluator_Destroy(Evaluator* ev) {
    DeleteCriticalSection(&ev->lock);
}

void Evaluator_OnTradeExec(Evaluator* ev, const TradeExecMsg* m) {
    if (m->hour >= PROTOCOL_HOURS_PER_DAY) return;
    EnterCriticalSection(&ev->lock);
    if (m->side == SIDE_BUY) ev->hours[m->hour].buyQty += m->exec_qty_kwh;
    else ev->hours[m->hour].sellQty += m->exec_qty_kwh;
    LeaveCriticalSection(&ev->lock);
}

void Evaluator_OnHourResult(Evaluator* ev, const HourResultMsg* m) {
    if (m->hour >= PROTOCOL_HOURS_PER_DAY) return;
    EnterCriticalSection(&ev->lock);
    HourBalance* h = &ev->hours[m->hour];
    if (!h->resultReceived) {
        h->resultReceived = true;
        h->reportedQty = m->total_qty_kwh;
        h->reportedAvgCents = m->avg_price_cents;
    }
    else if (h->reportedQty != m->total_qty_kwh || h->reportedAvgCents != m->avg_price_cents) {
        h->resultsDiffer = true;
    }
    LeaveCriticalSection(&ev->lock);
}

bool Evaluator_CheckHour(Evaluator* ev, unsigned int hour, HourBalance* balance) {
    if (hour >= PROTOCOL_HOURS_PER_DAY) return false;
    EnterCriticalSection(&ev->lock);
    const HourBalance h = ev->hours[hour];
    LeaveCriticalSection(&ev->lock);
    if (balance) *balance = h;
    return h.resultReceived && !h.resultsDiffer && h.buyQty == h.sellQty && h.buyQty == h.reportedQty;
}

int Evaluator_PrintReport(Evaluator* ev) {
    int failed = 0;
    printf("Sat |     BUY kWh |    SELL kWh | HOUR_RESULT | Prosek (c) | Bilans\n");
    for (unsigned int hour = 0; hour < PROTOCOL_HOURS_PER_DAY; ++hour) {
        HourBalance h;
        const bool ok = Evaluator_CheckHour(ev, hour, &h);
        if (!ok) ++failed;
        printf("%3u | %11llu | %11llu | %11llu | %10llu | %s\n", hour, h.buyQty, h.sellQty,
               h.reportedQty, h.reportedAvgCents,
               ok ? "OK" : (h.resultReceived ? "GRESKA" : "NEMA REZULTATA"));
    }
    return failed;
}
