#include "MarketRuntime.h"
#include "RingBuffer.h"
#include "Protocol.h"

namespace {
bool ProcessSubmitRequest(const Request& request) {
    MarketEngine* engine = Market_GetEngine();
    if (!engine || request.side > SIDE_SELL) return false;

    Offer offer = {};
    offer.offerId = request.offer_id;
    offer.traderId = request.trader_id;
    offer.sequenceNumber = request.seq_num;
    offer.priceCents = request.price_cents;
    offer.remainingQuantity = request.qty_kwh;
    offer.hour = request.hour;
    offer.side = request.side == SIDE_BUY ? OFFER_BUY : OFFER_SELL;
    return engine->submitOffer(offer, 0) == ENGINE_OK;
}
}

DWORD WINAPI WorkerThread(LPVOID ringBuffer) {
    RingBuffer* requests = static_cast<RingBuffer*>(ringBuffer);
    if (!requests) return 0;

    Request request = {};
    while (RingBuffer_Pop(requests, &request)) {
        if (request.msg_type == MSG_SUBMIT_OFFER) {
            ProcessSubmitRequest(request);
        }
    }
    return 0;
}
