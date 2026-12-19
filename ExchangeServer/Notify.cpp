#include "Notify.h"
#include "Sessions.h"
#include "MessageIO.h"
#include "Serialization.h"

/* Pravi ceo okvir poruke i stavlja ga u red trgovca. */
static void sendToTrader(uint32_t traderId, uint8_t type, uint8_t flags, const uint8_t* body, int bodyLength) {
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    const int length = buildMessage(type, flags, body, static_cast<uint32_t>(bodyLength), frame);
    Sessions_SendToTrader(traderId, frame, length);
}

void Notify_OfferAck(uint32_t trader_id, const OfferAckMsg* m) {
    uint8_t body[BODY_SIZE_OFFER_ACK];
    sendToTrader(trader_id, MSG_OFFER_ACK, 0, body, serializeOfferAck(m, body));
}

void Notify_TradeExec(uint32_t trader_id, const TradeExecMsg* m, bool is_taker) {
    uint8_t body[BODY_SIZE_TRADE_EXEC];
    const uint8_t flags = is_taker ? PROTOCOL_FLAG_IS_TAKER : 0;
    sendToTrader(trader_id, MSG_TRADE_EXEC, flags, body, serializeTradeExec(m, body));
}

void Notify_OfferExpired(uint32_t trader_id, const OfferExpiredMsg* m) {
    uint8_t body[BODY_SIZE_OFFER_EXPIRED];
    sendToTrader(trader_id, MSG_OFFER_EXPIRED, 0, body, serializeOfferExpired(m, body));
}

void Notify_Error(uint32_t trader_id, uint16_t code, uint64_t ref_id) {
    const ErrorMsg message = { code, ref_id };
    uint8_t body[BODY_SIZE_ERROR];
    sendToTrader(trader_id, MSG_ERROR, 0, body, serializeError(&message, body));
}

void Notify_HourResultAll(const HourResultMsg* m) {
    uint8_t body[BODY_SIZE_HOUR_RESULT];
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    const int bodyLength = serializeHourResult(m, body);
    const int length = buildMessage(MSG_HOUR_RESULT, 0, body, static_cast<uint32_t>(bodyLength), frame);
    Sessions_Broadcast(frame, length);
}
