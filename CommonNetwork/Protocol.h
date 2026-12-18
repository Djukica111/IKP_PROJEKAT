#pragma once
/*
 * Protocol.h
 * Definicije aplikativnog protokola berze elektricne energije (poglavlje 3).
 *
 * Svaka poruka = zaglavlje fiksne duzine (6 B) + telo promenljive duzine.
 * Sva visebajtna polja se na mrezi prenose u big-endian redosledu.
 * Cena se prenosi u centima (uint64), kolicina u kWh (uint64).
 * Strukture ispod su ISKLJUCIVO memorijska reprezentacija - nikad se ne salju
 * direktno na soket (struct padding); za to sluzi Serialization.h.
 */

#include <stdint.h>

/* ---------------- Zaglavlje ---------------- */

/* Velicina zaglavlja u bajtovima: payload_length(4) + msg_type(1) + flags(1). */
#define PROTOCOL_HEADER_SIZE 6

/* Bit 0 polja flags kod TRADE_EXEC: 1 = agresivna (taker) ponuda, 0 = pasivna (maker). */
#define PROTOCOL_FLAG_IS_TAKER 0x01

/* Broj sati trgovanja narednog dana (0..23). */
#define PROTOCOL_HOURS_PER_DAY 24

/* Tipovi poruka (polje msg_type u zaglavlju). */
enum MsgType : uint8_t {
    MSG_LOGIN         = 0x01, /* Klijent -> Server */
    MSG_SUBMIT_OFFER  = 0x02, /* Klijent -> Server */
    MSG_CANCEL_OFFER  = 0x03, /* Klijent -> Server */
    MSG_OFFER_ACK     = 0x04, /* Server -> Klijent */
    MSG_TRADE_EXEC    = 0x05, /* Server -> Klijent */
    MSG_HOUR_RESULT   = 0x06, /* Server -> Svi     */
    MSG_OFFER_EXPIRED = 0x07, /* Server -> Klijent */
    MSG_ERROR         = 0x08  /* Server -> Klijent */
};

/* Velicine tela poruka u bajtovima (bez zaglavlja). */
#define BODY_SIZE_LOGIN          4
#define BODY_SIZE_SUBMIT_OFFER  26
#define BODY_SIZE_CANCEL_OFFER   9
#define BODY_SIZE_OFFER_ACK     18
#define BODY_SIZE_TRADE_EXEC    50
#define BODY_SIZE_HOUR_RESULT   17
#define BODY_SIZE_OFFER_EXPIRED 17
#define BODY_SIZE_ERROR         10

/* Najvece telo poruke - koristi se za velicinu prijemnih bafera. */
#define PROTOCOL_MAX_BODY_SIZE  BODY_SIZE_TRADE_EXEC

/* Strana ponude na mrezi (vrednosti se poklapaju sa OFFER_BUY/OFFER_SELL iz Domain.h;
 * drugacije ime da se ne sudari sa enum OfferSide iz CommonDataStructures). */
enum WireSide : uint8_t {
    SIDE_BUY  = 0,
    SIDE_SELL = 1
};

/* Status ponude u OFFER_ACK poruci. */
enum OfferStatus : uint8_t {
    OFFER_STATUS_ACTIVE    = 0,
    OFFER_STATUS_CANCELLED = 1
};

/*
 * Kodovi gresaka u ERROR_MSG poruci (dogovor tima).
 * ref_id u ERROR_MSG: za CANCEL offer_id, za SUBMIT client_ts_us (ponuda jos nema ID), inace 0.
 * Neispravno zaglavlje poruke (nepoznat tip / pogresna duzina) ne salje gresku - veza se prekida.
 */
enum ErrorCode : uint16_t {
    ERR_NONE                = 0,
    ERR_MARKET_CLOSED       = 1, /* trgovanje za sat je zatvoreno */
    ERR_UNAUTHORIZED_CANCEL = 2, /* povlacenje tudje ponude */
    ERR_OFFER_NOT_FOUND     = 3, /* ponuda ne postoji ili je vec ispunjena */
    ERR_INVALID_REQUEST     = 4, /* sat van 0..23, side nije 0/1, cena ili kolicina 0 / prevelika */
    ERR_NOT_LOGGED_IN       = 5, /* SUBMIT/CANCEL pre LOGIN poruke */
    ERR_ALREADY_LOGGED_IN   = 6  /* trader_id je vec prijavljen (ili sesija salje drugi LOGIN) */
};

/* ---------------- Memorijske strukture poruka ---------------- */

/* Zaglavlje poruke. */
struct MsgHeader {
    uint32_t payload_length; /* duzina tela u bajtovima (bez zaglavlja) */
    uint8_t  msg_type;       /* MsgType */
    uint8_t  flags;          /* PROTOCOL_FLAG_* */
};

/* LOGIN (0x01): prijava trgovca. */
struct LoginMsg {
    uint32_t trader_id;
};

/* SUBMIT_OFFER (0x02): nova ponuda. */
struct SubmitOfferMsg {
    uint8_t  side;         /* WireSide */
    uint8_t  hour;         /* 0..23 */
    uint64_t price_cents;
    uint64_t qty_kwh;
    uint64_t client_ts_us; /* QPC vremenska oznaka klijenta (za latenciju) */
};

/* CANCEL_OFFER (0x03): povlacenje ponude. */
struct CancelOfferMsg {
    uint8_t  hour;
    uint64_t offer_id;
};

/* OFFER_ACK (0x04): potvrda prijema/povlacenja ponude. */
struct OfferAckMsg {
    uint64_t offer_id;
    uint8_t  hour;
    uint8_t  status;       /* OfferStatus */
    uint64_t client_ts_us; /* kopija iz SUBMIT_OFFER */
};

/* TRADE_EXEC (0x05): izvrsena transakcija (salje se obema stranama). */
struct TradeExecMsg {
    uint64_t tx_id;
    uint64_t offer_id;
    uint8_t  hour;
    uint8_t  side;
    uint64_t exec_price_cents;
    uint64_t exec_qty_kwh;
    uint64_t remaining_qty_kwh;
    uint64_t client_ts_us;
};

/* HOUR_RESULT (0x06): statistika zatvorenog sata (broadcast). */
struct HourResultMsg {
    uint8_t  hour;
    uint64_t total_qty_kwh;
    uint64_t avg_price_cents;
};

/* OFFER_EXPIRED (0x07): neispunjena ponuda istekla zatvaranjem sata. */
struct OfferExpiredMsg {
    uint64_t offer_id;
    uint8_t  hour;
    uint64_t unfulfilled_qty_kwh;
};

/* ERROR_MSG (0x08): greska u obradi zahteva. */
struct ErrorMsg {
    uint16_t error_code; /* ErrorCode */
    uint64_t ref_id;     /* offer_id ili trader_id na koji se greska odnosi (0 ako nema) */
};

/*
 * Vraca ocekivanu velicinu tela za dati tip poruke.
 * Parametar: msgType - vrednost iz MsgType.
 * Povratna vrednost: velicina tela u bajtovima, ili -1 za nepoznat tip.
 */
inline int protocolBodySize(uint8_t msgType) {
    switch (msgType) {
    case MSG_LOGIN:         return BODY_SIZE_LOGIN;
    case MSG_SUBMIT_OFFER:  return BODY_SIZE_SUBMIT_OFFER;
    case MSG_CANCEL_OFFER:  return BODY_SIZE_CANCEL_OFFER;
    case MSG_OFFER_ACK:     return BODY_SIZE_OFFER_ACK;
    case MSG_TRADE_EXEC:    return BODY_SIZE_TRADE_EXEC;
    case MSG_HOUR_RESULT:   return BODY_SIZE_HOUR_RESULT;
    case MSG_OFFER_EXPIRED: return BODY_SIZE_OFFER_EXPIRED;
    case MSG_ERROR:         return BODY_SIZE_ERROR;
    default:                return -1;
    }
}
