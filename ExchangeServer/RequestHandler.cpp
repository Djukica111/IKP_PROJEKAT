#include "RequestHandler.h"
#include "MessageIO.h"
#include "RingBuffer.h"
#include "Serialization.h"
#include "Sessions.h"

/* Poslednji dodeljeni redni broj; raste kroz ceo rad servera. Za SUBMIT je to i offer_id. */
static volatile LONGLONG g_globalSeq = 0;

static void sendError(int sessionIndex, uint16_t code, uint64_t refId) {
    const ErrorMsg message = { code, refId };
    uint8_t body[BODY_SIZE_ERROR];
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    const int bodyLength = serializeError(&message, body);
    const int length = buildMessage(MSG_ERROR, 0, body, static_cast<uint32_t>(bodyLength), frame);
    Sessions_SendToSession(sessionIndex, frame, length);
}

/* Dopunjava zahtev podacima iz sesije i stavlja ga u bafer. refId ide u gresku pre prijave. */
static void enqueueRequest(int sessionIndex, Request* request, uint64_t refId, RingBuffer* requests) {
    if (!Sessions_GetTrader(sessionIndex, &request->trader_id)) {
        sendError(sessionIndex, ERR_NOT_LOGGED_IN, refId);
        return;
    }
    request->seq_num = static_cast<uint64_t>(InterlockedIncrement64(&g_globalSeq));
    RingBuffer_Push(requests, request); /* false samo pri gasenju, kada se zahtev odbacuje */
}

bool RequestHandler_Process(int sessionIndex, const MsgHeader* header, const uint8_t* body, void* ringBuffer) {
    RingBuffer* requests = static_cast<RingBuffer*>(ringBuffer);
    const int length = static_cast<int>(header->payload_length);

    switch (header->msg_type) {
    case MSG_LOGIN: {
        LoginMsg message;
        if (!deserializeLogin(body, length, &message)) return false;
        const uint16_t result = Sessions_Login(sessionIndex, message.trader_id);
        if (result != ERR_NONE) sendError(sessionIndex, result, 0);
        return true;
    }
    case MSG_SUBMIT_OFFER: {
        SubmitOfferMsg message;
        if (!deserializeSubmitOffer(body, length, &message)) return false;
        Request request = {};
        request.msg_type = MSG_SUBMIT_OFFER;
        request.side = message.side;
        request.hour = message.hour;
        request.price_cents = message.price_cents;
        request.qty_kwh = message.qty_kwh;
        request.client_ts_us = message.client_ts_us;
        enqueueRequest(sessionIndex, &request, message.client_ts_us, requests);
        return true;
    }
    case MSG_CANCEL_OFFER: {
        CancelOfferMsg message;
        if (!deserializeCancelOffer(body, length, &message)) return false;
        Request request = {};
        request.msg_type = MSG_CANCEL_OFFER;
        request.hour = message.hour;
        request.offer_id = message.offer_id;
        enqueueRequest(sessionIndex, &request, message.offer_id, requests);
        return true;
    }
    default:
        return false;
    }
}
