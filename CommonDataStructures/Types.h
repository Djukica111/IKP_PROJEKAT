#pragma once
/*
 * Types.h
 * Zajednicki tipovi koje dele mrezni deo servera (Vukasin) i trzisna logika (Jovana).
 * Menja se samo uz dogovor oba clana tima.
 */

#include <stdint.h>

/*
 * Zahtev koji Network I/O nit stavlja u kruzni bafer, a radna nit ga preuzima.
 * Nastaje iz poruka SUBMIT_OFFER i CANCEL_OFFER; LOGIN se obradjuje u I/O niti i ne ulazi u bafer.
 *
 * Dogovor:
 *  - trader_id se uzima iz sesije (prijavljeni trgovac), nikad iz same poruke;
 *  - seq_num dodeljuje I/O nit (InterlockedIncrement64), globalno rastuci;
 *  - za SUBMIT_OFFER offer_id nove ponude = seq_num;
 *  - za CANCEL_OFFER se popunjavaju samo hour i offer_id.
 */
struct Request {
    uint8_t  msg_type;     /* MSG_SUBMIT_OFFER ili MSG_CANCEL_OFFER (Protocol.h) */
    uint8_t  side;         /* SUBMIT: 0 = BUY, 1 = SELL */
    uint8_t  hour;         /* 0..23 */
    uint32_t trader_id;    /* iz sesije */
    uint64_t seq_num;      /* dodeljuje I/O nit */
    uint64_t offer_id;     /* CANCEL: ponuda koja se povlaci */
    uint64_t price_cents;  /* SUBMIT */
    uint64_t qty_kwh;      /* SUBMIT */
    uint64_t client_ts_us; /* SUBMIT: kopira se u OFFER_ACK i TRADE_EXEC */
};
