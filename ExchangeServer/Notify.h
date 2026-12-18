#pragma once
/*
 * Notify.h
 * Slanje obavestenja trgovcima (implementira Vukasin, pozivaju radne niti i Market Closer).
 *
 * Svaka funkcija serijalizuje poruku i stavlja je u OutboxQueue trgovca; samo slanje
 * obavlja Notification Sender nit. Ako trgovac nije povezan, poruka se tiho preskace.
 *
 * PRAVILO: nijedna Notify_* funkcija se ne poziva dok se drzi hourLock[h].
 */

#include <stdint.h>
#include "Protocol.h"

/* OFFER_ACK: potvrda prijema ponude (status ACTIVE) ili povlacenja (status CANCELLED, client_ts_us = 0). */
void Notify_OfferAck(uint32_t trader_id, const OfferAckMsg* m);

/* TRADE_EXEC: po jedna poruka kupcu i prodavcu; is_taker = true za ponudu sa vecim seq_num. */
void Notify_TradeExec(uint32_t trader_id, const TradeExecMsg* m, bool is_taker);

/* OFFER_EXPIRED: neispunjen ostatak ponude pri zatvaranju sata. */
void Notify_OfferExpired(uint32_t trader_id, const OfferExpiredMsg* m);

/* ERROR_MSG: code iz ErrorCode; ref_id = offer_id za CANCEL, client_ts_us za SUBMIT, inace 0. */
void Notify_Error(uint32_t trader_id, uint16_t code, uint64_t ref_id);

/* HOUR_RESULT: salje se svim povezanim trgovcima. */
void Notify_HourResultAll(const HourResultMsg* m);
