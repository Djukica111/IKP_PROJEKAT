#include "TestTrader.h"
#include "Serialization.h"

static void storeMessage(const MsgHeader* header, const uint8_t* body, void* context) {
    TestTrader* trader = static_cast<TestTrader*>(context);
    const int length = static_cast<int>(header->payload_length);
    TraderMessage m = {};
    m.type = header->msg_type;
    m.isTaker = (header->flags & PROTOCOL_FLAG_IS_TAKER) != 0;
    bool valid = false;
    switch (header->msg_type) {
    case MSG_OFFER_ACK:     valid = deserializeOfferAck(body, length, &m.ack); break;
    case MSG_TRADE_EXEC:    valid = deserializeTradeExec(body, length, &m.trade); break;
    case MSG_HOUR_RESULT:   valid = deserializeHourResult(body, length, &m.result); break;
    case MSG_OFFER_EXPIRED: valid = deserializeOfferExpired(body, length, &m.expired); break;
    case MSG_ERROR:         valid = deserializeError(body, length, &m.error); break;
    }
    EnterCriticalSection(&trader->lock);
    if (valid && trader->count < TRADER_MAX_MESSAGES) trader->messages[trader->count++] = m;
    LeaveCriticalSection(&trader->lock);
}

bool Trader_Connect(TestTrader* trader, unsigned short port, uint32_t traderId) {
    trader->count = 0;
    InitializeCriticalSection(&trader->lock);
    if (Client_Connect(&trader->connection, "127.0.0.1", port, traderId, storeMessage, trader)) return true;
    DeleteCriticalSection(&trader->lock);
    return false;
}

void Trader_Disconnect(TestTrader* trader) {
    Client_Disconnect(&trader->connection);
    DeleteCriticalSection(&trader->lock);
}

/* Vraca broj poruka datog tipa, a n-tu kopira u message (moze 0). */
static int findMessage(TestTrader* trader, uint8_t type, int n, TraderMessage* message) {
    int found = 0;
    EnterCriticalSection(&trader->lock);
    for (int i = 0; i < trader->count; ++i) {
        if (type != 0 && trader->messages[i].type != type) continue;
        if (found++ == n && message) *message = trader->messages[i];
    }
    LeaveCriticalSection(&trader->lock);
    return found;
}

int Trader_Count(TestTrader* trader, uint8_t type) {
    return findMessage(trader, type, -1, 0);
}

bool Trader_Wait(TestTrader* trader, uint8_t type, int n, TraderMessage* message, unsigned int timeoutMs) {
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    while (findMessage(trader, type, n, message) <= n) {
        if (GetTickCount64() >= deadline) return false;
        Sleep(5);
    }
    return true;
}

/* Ceka novu potvrdu ili gresku. Vraca kod greske, ERR_NONE uz popunjen ack, ili 0xFFFF. */
static uint16_t waitReply(TestTrader* trader, int acks, int errors, OfferAckMsg* ack) {
    const ULONGLONG deadline = GetTickCount64() + 3000;
    TraderMessage message;
    while (GetTickCount64() < deadline) {
        if (findMessage(trader, MSG_OFFER_ACK, acks, &message) > acks) {
            *ack = message.ack;
            return ERR_NONE;
        }
        if (findMessage(trader, MSG_ERROR, errors, &message) > errors) return message.error.error_code;
        Sleep(5);
    }
    return 0xFFFF;
}

uint64_t Trader_Submit(TestTrader* trader, uint8_t side, uint8_t hour, uint64_t priceCents, uint64_t qtyKwh) {
    OfferAckMsg ack = {};
    const int acks = Trader_Count(trader, MSG_OFFER_ACK);
    const int errors = Trader_Count(trader, MSG_ERROR);
    if (!Client_SubmitOffer(&trader->connection, side, hour, priceCents, qtyKwh)) return 0;
    if (waitReply(trader, acks, errors, &ack) != ERR_NONE) return 0;
    return ack.status == OFFER_STATUS_ACTIVE && ack.hour == hour ? ack.offer_id : 0;
}

uint16_t Trader_Cancel(TestTrader* trader, uint8_t hour, uint64_t offerId) {
    OfferAckMsg ack = {};
    const int acks = Trader_Count(trader, MSG_OFFER_ACK);
    const int errors = Trader_Count(trader, MSG_ERROR);
    if (!Client_CancelOffer(&trader->connection, hour, offerId)) return 0xFFFF;
    const uint16_t result = waitReply(trader, acks, errors, &ack);
    if (result == ERR_NONE && (ack.offer_id != offerId || ack.status != OFFER_STATUS_CANCELLED)) return 0xFFFF;
    return result;
}
