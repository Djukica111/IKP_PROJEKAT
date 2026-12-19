/*
 * Notify.cpp
 * PRIVREMENA implementacija: samo ispisuje obavestenja na konzolu.
 * Zamenjuje se sesijama i OutboxQueue redovima u grani feature/server-mreza.
 */
#include "Notify.h"
#include <stdio.h>

void Notify_OfferAck(uint32_t trader_id, const OfferAckMsg* m) {
    printf("[%u] OFFER_ACK ponuda=%llu sat=%u status=%u\n", trader_id, m->offer_id, m->hour, m->status);
}

void Notify_TradeExec(uint32_t trader_id, const TradeExecMsg* m, bool is_taker) {
    printf("[%u] TRADE_EXEC tx=%llu ponuda=%llu sat=%u cena=%llu kolicina=%llu preostalo=%llu %s\n",
           trader_id, m->tx_id, m->offer_id, m->hour, m->exec_price_cents, m->exec_qty_kwh,
           m->remaining_qty_kwh, is_taker ? "taker" : "maker");
}

void Notify_OfferExpired(uint32_t trader_id, const OfferExpiredMsg* m) {
    printf("[%u] OFFER_EXPIRED ponuda=%llu sat=%u neispunjeno=%llu\n",
           trader_id, m->offer_id, m->hour, m->unfulfilled_qty_kwh);
}

void Notify_Error(uint32_t trader_id, uint16_t code, uint64_t ref_id) {
    printf("[%u] ERROR_MSG kod=%u ref=%llu\n", trader_id, code, ref_id);
}

void Notify_HourResultAll(const HourResultMsg* m) {
    printf("[svi] HOUR_RESULT sat=%u ukupno=%llu prosek=%llu\n", m->hour, m->total_qty_kwh, m->avg_price_cents);
}
