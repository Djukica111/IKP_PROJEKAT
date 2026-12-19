#include "MarketRuntime.h"
#include "RingBuffer.h"
#include "Notify.h"

namespace {
/* Prevodi rezultat engine-a u kod greske iz protokola. */
uint16_t ToErrorCode(EngineResult result) {
    switch (result) {
    case ENGINE_MARKET_CLOSED:   return ERR_MARKET_CLOSED;
    case ENGINE_UNAUTHORIZED:    return ERR_UNAUTHORIZED_CANCEL;
    case ENGINE_OFFER_NOT_FOUND: return ERR_OFFER_NOT_FOUND;
    default:                     return ERR_INVALID_REQUEST; /* protokol nema kod za gresku servera */
    }
}

void SendAck(const Request& request, uint64_t offerId, uint8_t status, uint64_t clientTimestampUs) {
    OfferAckMsg message = {};
    message.offer_id = offerId;
    message.hour = request.hour;
    message.status = status;
    message.client_ts_us = clientTimestampUs;
    Notify_OfferAck(request.trader_id, &message);
}

/* Salje TRADE_EXEC kupcu i prodavcu, svakom sa podacima njegove ponude. */
void SendTrade(const Transaction& transaction) {
    TradeExecMsg message = {};
    message.tx_id = transaction.transactionId;
    message.hour = static_cast<uint8_t>(transaction.hour);
    message.exec_price_cents = transaction.priceCents;
    message.exec_qty_kwh = transaction.quantity;

    message.offer_id = transaction.buyOfferId;
    message.side = SIDE_BUY;
    message.remaining_qty_kwh = transaction.buyRemaining;
    message.client_ts_us = transaction.buyTimestampUs;
    Notify_TradeExec(static_cast<uint32_t>(transaction.buyerTraderId), &message, transaction.buyerIsTaker);

    message.offer_id = transaction.sellOfferId;
    message.side = SIDE_SELL;
    message.remaining_qty_kwh = transaction.sellRemaining;
    message.client_ts_us = transaction.sellTimestampUs;
    Notify_TradeExec(static_cast<uint32_t>(transaction.sellerTraderId), &message, !transaction.buyerIsTaker);
}

void ProcessSubmit(MarketEngine* engine, const Request& request, DynamicArray<Transaction>* trades) {
    if (request.side > SIDE_SELL) {
        Notify_Error(request.trader_id, ERR_INVALID_REQUEST, request.client_ts_us);
        return;
    }

    Offer offer = {};
    offer.offerId = request.seq_num; /* dogovor: offer_id = seq_num */
    offer.traderId = request.trader_id;
    offer.sequenceNumber = request.seq_num;
    offer.priceCents = request.price_cents;
    offer.remainingQuantity = request.qty_kwh;
    offer.clientTimestampUs = request.client_ts_us;
    offer.hour = request.hour;
    offer.side = request.side == SIDE_BUY ? OFFER_BUY : OFFER_SELL;

    /* Engine otpusta hourLock pre povratka, pa se sve poruke salju van brave. */
    trades->clear();
    const EngineResult result = engine->submitOffer(offer, trades);
    if (result != ENGINE_OK) {
        Notify_Error(request.trader_id, ToErrorCode(result), request.client_ts_us);
        return;
    }
    SendAck(request, offer.offerId, OFFER_STATUS_ACTIVE, request.client_ts_us);
    for (size_t i = 0; i < trades->size(); ++i) SendTrade((*trades)[i]);
}

void ProcessCancel(MarketEngine* engine, const Request& request) {
    const EngineResult result = engine->cancelOffer(request.hour, request.offer_id, request.trader_id);
    if (result != ENGINE_OK) {
        Notify_Error(request.trader_id, ToErrorCode(result), request.offer_id);
        return;
    }
    SendAck(request, request.offer_id, OFFER_STATUS_CANCELLED, 0);
}
}

DWORD WINAPI WorkerThread(LPVOID ringBuffer) {
    RingBuffer* requests = static_cast<RingBuffer*>(ringBuffer);
    MarketEngine* engine = Market_GetEngine();
    if (!requests || !engine) return 0;

    DynamicArray<Transaction> trades; /* ponovo se koristi za svaki zahtev */
    Request request = {};
    while (RingBuffer_Pop(requests, &request)) {
        if (request.msg_type == MSG_SUBMIT_OFFER) ProcessSubmit(engine, request, &trades);
        else if (request.msg_type == MSG_CANCEL_OFFER) ProcessCancel(engine, request);
    }
    return 0;
}
