#include "MessageFormat.h"
#include "Serialization.h"
#include <stdio.h>

/* Bafer za jedan broj; 20 cifara, decimalna tacka i '\0'. */
struct NumberText {
    char value[24];
};

/* Ceo i decimalni deo se racunaju celobrojno: 5025 centi je "50.25". */
static NumberText formatPrice(uint64_t cents) {
    NumberText text;
    sprintf_s(text.value, "%llu.%02llu", cents / 100, cents % 100);
    return text;
}

static NumberText formatQuantity(uint64_t kwh) {
    NumberText text;
    sprintf_s(text.value, "%llu.%03llu", kwh / 1000, kwh % 1000);
    return text;
}

const char* ErrorCode_Text(uint16_t code) {
    switch (code) {
    case ERR_MARKET_CLOSED:       return "trgovanje za taj sat je zatvoreno";
    case ERR_UNAUTHORIZED_CANCEL: return "ponuda pripada drugom trgovcu";
    case ERR_OFFER_NOT_FOUND:     return "ponuda ne postoji ili je vec ispunjena";
    case ERR_INVALID_REQUEST:     return "neispravan zahtev";
    case ERR_NOT_LOGGED_IN:       return "trgovac nije prijavljen";
    case ERR_ALREADY_LOGGED_IN:   return "trgovac je vec prijavljen";
    default:                      return "nepoznata greska";
    }
}

bool Message_Format(const MsgHeader* header, const uint8_t* body, char* text) {
    const int length = static_cast<int>(header->payload_length);
    switch (header->msg_type) {
    case MSG_OFFER_ACK: {
        OfferAckMsg m;
        if (!deserializeOfferAck(body, length, &m)) return false;
        sprintf_s(text, MESSAGE_TEXT_SIZE, "Ponuda %llu za sat %u je %s", m.offer_id, m.hour,
                  m.status == OFFER_STATUS_CANCELLED ? "povucena" : "prihvacena");
        return true;
    }
    case MSG_TRADE_EXEC: {
        TradeExecMsg m;
        if (!deserializeTradeExec(body, length, &m)) return false;
        sprintf_s(text, MESSAGE_TEXT_SIZE,
                  "TRANSAKCIJA #%llu: %s %s MWh po %s EUR/MWh, ponuda %llu, sat %u, preostalo %s MWh",
                  m.tx_id, m.side == SIDE_BUY ? "kupljeno" : "prodato", formatQuantity(m.exec_qty_kwh).value,
                  formatPrice(m.exec_price_cents).value, m.offer_id, m.hour, formatQuantity(m.remaining_qty_kwh).value);
        return true;
    }
    case MSG_HOUR_RESULT: {
        HourResultMsg m;
        if (!deserializeHourResult(body, length, &m)) return false;
        if (m.total_qty_kwh == 0) sprintf_s(text, MESSAGE_TEXT_SIZE, "Sat %u je zatvoren bez transakcija", m.hour);
        else sprintf_s(text, MESSAGE_TEXT_SIZE, "Sat %u je zatvoren: ukupno %s MWh, prosecna cena %s EUR/MWh",
                       m.hour, formatQuantity(m.total_qty_kwh).value, formatPrice(m.avg_price_cents).value);
        return true;
    }
    case MSG_OFFER_EXPIRED: {
        OfferExpiredMsg m;
        if (!deserializeOfferExpired(body, length, &m)) return false;
        sprintf_s(text, MESSAGE_TEXT_SIZE, "Ponuda %llu za sat %u je istekla, neispunjeno %s MWh",
                  m.offer_id, m.hour, formatQuantity(m.unfulfilled_qty_kwh).value);
        return true;
    }
    case MSG_ERROR: {
        ErrorMsg m;
        if (!deserializeError(body, length, &m)) return false;
        /* ref_id je offer_id samo kod povlacenja; kod ponude je vremenska oznaka, pa se ne ispisuje. */
        if (m.error_code == ERR_UNAUTHORIZED_CANCEL || m.error_code == ERR_OFFER_NOT_FOUND)
            sprintf_s(text, MESSAGE_TEXT_SIZE, "GRESKA %u: %s (ponuda %llu)", m.error_code, ErrorCode_Text(m.error_code), m.ref_id);
        else sprintf_s(text, MESSAGE_TEXT_SIZE, "GRESKA %u: %s", m.error_code, ErrorCode_Text(m.error_code));
        return true;
    }
    default:
        return false;
    }
}
