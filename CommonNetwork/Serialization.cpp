#include "Serialization.h"

/* ---------------- Konverzija redosleda bajtova ---------------- */

uint64_t hostToNet64(uint64_t value) {
    uint8_t bytes[8];
    for (int i = 0; i < 8; i++) {
        bytes[i] = (uint8_t)(value >> (56 - 8 * i)); /* najvisi bajt prvi */
    }
    uint64_t result = 0;
    uint8_t* r = (uint8_t*)&result;
    for (int i = 0; i < 8; i++) {
        r[i] = bytes[i];
    }
    return result;
}

uint64_t netToHost64(uint64_t value) {
    const uint8_t* bytes = (const uint8_t*)&value;
    uint64_t result = 0;
    for (int i = 0; i < 8; i++) {
        result = (result << 8) | bytes[i];
    }
    return result;
}

/* ---------------- Primitivni upis / citanje (big-endian) ---------------- */

void writeU8(uint8_t* buf, int* pos, uint8_t value) {
    buf[(*pos)++] = value;
}

void writeU16(uint8_t* buf, int* pos, uint16_t value) {
    buf[(*pos)++] = (uint8_t)(value >> 8);
    buf[(*pos)++] = (uint8_t)(value);
}

void writeU32(uint8_t* buf, int* pos, uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        buf[(*pos)++] = (uint8_t)(value >> shift);
    }
}

void writeU64(uint8_t* buf, int* pos, uint64_t value) {
    for (int shift = 56; shift >= 0; shift -= 8) {
        buf[(*pos)++] = (uint8_t)(value >> shift);
    }
}

uint8_t readU8(const uint8_t* buf, int* pos) {
    return buf[(*pos)++];
}

uint16_t readU16(const uint8_t* buf, int* pos) {
    uint16_t v = (uint16_t)((buf[*pos] << 8) | buf[*pos + 1]);
    *pos += 2;
    return v;
}

uint32_t readU32(const uint8_t* buf, int* pos) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        v = (v << 8) | buf[(*pos)++];
    }
    return v;
}

uint64_t readU64(const uint8_t* buf, int* pos) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) {
        v = (v << 8) | buf[(*pos)++];
    }
    return v;
}

/* ---------------- Zaglavlje ---------------- */

int serializeHeader(const MsgHeader* header, uint8_t* out) {
    int pos = 0;
    writeU32(out, &pos, header->payload_length);
    writeU8(out, &pos, header->msg_type);
    writeU8(out, &pos, header->flags);
    return pos;
}

void deserializeHeader(const uint8_t* in, MsgHeader* header) {
    int pos = 0;
    header->payload_length = readU32(in, &pos);
    header->msg_type = readU8(in, &pos);
    header->flags = readU8(in, &pos);
}

bool validateHeader(const MsgHeader* header) {
    int expected = protocolBodySize(header->msg_type);
    return expected >= 0 && header->payload_length == (uint32_t)expected;
}

/* ---------------- Tela poruka ---------------- */

int serializeLogin(const LoginMsg* msg, uint8_t* out) {
    int pos = 0;
    writeU32(out, &pos, msg->trader_id);
    return pos;
}

bool deserializeLogin(const uint8_t* in, int len, LoginMsg* msg) {
    if (len != BODY_SIZE_LOGIN) return false;
    int pos = 0;
    msg->trader_id = readU32(in, &pos);
    return true;
}

int serializeSubmitOffer(const SubmitOfferMsg* msg, uint8_t* out) {
    int pos = 0;
    writeU8(out, &pos, msg->side);
    writeU8(out, &pos, msg->hour);
    writeU64(out, &pos, msg->price_cents);
    writeU64(out, &pos, msg->qty_kwh);
    writeU64(out, &pos, msg->client_ts_us);
    return pos;
}

bool deserializeSubmitOffer(const uint8_t* in, int len, SubmitOfferMsg* msg) {
    if (len != BODY_SIZE_SUBMIT_OFFER) return false;
    int pos = 0;
    msg->side = readU8(in, &pos);
    msg->hour = readU8(in, &pos);
    msg->price_cents = readU64(in, &pos);
    msg->qty_kwh = readU64(in, &pos);
    msg->client_ts_us = readU64(in, &pos);
    return true;
}

int serializeCancelOffer(const CancelOfferMsg* msg, uint8_t* out) {
    int pos = 0;
    writeU8(out, &pos, msg->hour);
    writeU64(out, &pos, msg->offer_id);
    return pos;
}

bool deserializeCancelOffer(const uint8_t* in, int len, CancelOfferMsg* msg) {
    if (len != BODY_SIZE_CANCEL_OFFER) return false;
    int pos = 0;
    msg->hour = readU8(in, &pos);
    msg->offer_id = readU64(in, &pos);
    return true;
}

int serializeOfferAck(const OfferAckMsg* msg, uint8_t* out) {
    int pos = 0;
    writeU64(out, &pos, msg->offer_id);
    writeU8(out, &pos, msg->hour);
    writeU8(out, &pos, msg->status);
    writeU64(out, &pos, msg->client_ts_us);
    return pos;
}

bool deserializeOfferAck(const uint8_t* in, int len, OfferAckMsg* msg) {
    if (len != BODY_SIZE_OFFER_ACK) return false;
    int pos = 0;
    msg->offer_id = readU64(in, &pos);
    msg->hour = readU8(in, &pos);
    msg->status = readU8(in, &pos);
    msg->client_ts_us = readU64(in, &pos);
    return true;
}

int serializeTradeExec(const TradeExecMsg* msg, uint8_t* out) {
    int pos = 0;
    writeU64(out, &pos, msg->tx_id);
    writeU64(out, &pos, msg->offer_id);
    writeU8(out, &pos, msg->hour);
    writeU8(out, &pos, msg->side);
    writeU64(out, &pos, msg->exec_price_cents);
    writeU64(out, &pos, msg->exec_qty_kwh);
    writeU64(out, &pos, msg->remaining_qty_kwh);
    writeU64(out, &pos, msg->client_ts_us);
    return pos;
}

bool deserializeTradeExec(const uint8_t* in, int len, TradeExecMsg* msg) {
    if (len != BODY_SIZE_TRADE_EXEC) return false;
    int pos = 0;
    msg->tx_id = readU64(in, &pos);
    msg->offer_id = readU64(in, &pos);
    msg->hour = readU8(in, &pos);
    msg->side = readU8(in, &pos);
    msg->exec_price_cents = readU64(in, &pos);
    msg->exec_qty_kwh = readU64(in, &pos);
    msg->remaining_qty_kwh = readU64(in, &pos);
    msg->client_ts_us = readU64(in, &pos);
    return true;
}

int serializeHourResult(const HourResultMsg* msg, uint8_t* out) {
    int pos = 0;
    writeU8(out, &pos, msg->hour);
    writeU64(out, &pos, msg->total_qty_kwh);
    writeU64(out, &pos, msg->avg_price_cents);
    return pos;
}

bool deserializeHourResult(const uint8_t* in, int len, HourResultMsg* msg) {
    if (len != BODY_SIZE_HOUR_RESULT) return false;
    int pos = 0;
    msg->hour = readU8(in, &pos);
    msg->total_qty_kwh = readU64(in, &pos);
    msg->avg_price_cents = readU64(in, &pos);
    return true;
}

int serializeOfferExpired(const OfferExpiredMsg* msg, uint8_t* out) {
    int pos = 0;
    writeU64(out, &pos, msg->offer_id);
    writeU8(out, &pos, msg->hour);
    writeU64(out, &pos, msg->unfulfilled_qty_kwh);
    return pos;
}

bool deserializeOfferExpired(const uint8_t* in, int len, OfferExpiredMsg* msg) {
    if (len != BODY_SIZE_OFFER_EXPIRED) return false;
    int pos = 0;
    msg->offer_id = readU64(in, &pos);
    msg->hour = readU8(in, &pos);
    msg->unfulfilled_qty_kwh = readU64(in, &pos);
    return true;
}

int serializeError(const ErrorMsg* msg, uint8_t* out) {
    int pos = 0;
    writeU16(out, &pos, msg->error_code);
    writeU64(out, &pos, msg->ref_id);
    return pos;
}

bool deserializeError(const uint8_t* in, int len, ErrorMsg* msg) {
    if (len != BODY_SIZE_ERROR) return false;
    int pos = 0;
    msg->error_code = readU16(in, &pos);
    msg->ref_id = readU64(in, &pos);
    return true;
}
