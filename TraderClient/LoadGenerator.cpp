#include "LoadGenerator.h"
#include "MessageFormat.h"
#include "Serialization.h"
#include <stdio.h>
#include <new>

static const ULONGLONG REPLY_TIMEOUT_MS = 30000;

/* Ponude su oko 50 EUR/MWh, pa se deo uparuje odmah, a deo ostaje u knjizi. */
static const uint64_t PRICE_LOW_CENTS = 4500;
static const uint32_t PRICE_RANGE_CENTS = 1001;
static const uint64_t QUANTITY_STEP_KWH = 100;
static const uint32_t QUANTITY_STEPS = 200;

/* xorshift32: broj od 0 do limit - 1. Stanje ne sme da bude 0. */
static uint32_t nextRandom(LoadTrader* t, uint32_t limit) {
    t->random ^= t->random << 13;
    t->random ^= t->random >> 17;
    t->random ^= t->random << 5;
    return t->random % limit;
}

/* Prijemna nit. */
static void onMessage(const MsgHeader* header, const uint8_t* body, void* context) {
    const uint64_t nowUs = Client_TimestampUs(); /* pre obrade, da ona ne udje u latenciju */
    LoadTrader* t = static_cast<LoadTrader*>(context);
    const int length = static_cast<int>(header->payload_length);
    Latency_OnMessage(&t->ackLatency, &t->tradeLatency, header, body, nowUs);
    InterlockedIncrement(&t->messages);

    if (header->msg_type == MSG_OFFER_ACK) {
        OfferAckMsg m;
        if (!deserializeOfferAck(body, length, &m)) return;
        if (m.status == OFFER_STATUS_ACTIVE) {
            const LoadOffer offer = { m.hour, m.offer_id };
            ++t->accepted;
            EnterCriticalSection(&t->lock);
            t->open.append(offer); /* bez memorije se ta ponuda samo ne povlaci */
            LeaveCriticalSection(&t->lock);
        }
        else ++t->cancelled;
        InterlockedIncrement(&t->replies);
    }
    else if (header->msg_type == MSG_TRADE_EXEC) {
        TradeExecMsg m;
        if (!deserializeTradeExec(body, length, &m)) return;
        ++t->trades;
        if (t->config->evaluator) Evaluator_OnTradeExec(t->config->evaluator, &m);
    }
    else if (header->msg_type == MSG_HOUR_RESULT) {
        HourResultMsg m;
        if (!deserializeHourResult(body, length, &m)) return;
        if (t->config->evaluator) Evaluator_OnHourResult(t->config->evaluator, &m);
        InterlockedIncrement(&t->hourResults);
    }
    else if (header->msg_type == MSG_ERROR) {
        ErrorMsg m;
        if (!deserializeError(body, length, &m)) return;
        if (m.error_code < LOAD_ERROR_CODES) ++t->errors[m.error_code];
        /* Odbijena prijava nije odgovor na ponudu ili povlacenje. */
        if (m.error_code != ERR_ALREADY_LOGGED_IN) InterlockedIncrement(&t->replies);
    }
}

/* Uzima nasumicnu potvrdjenu ponudu, najvise jednom. Moze da bude vec ispunjena ili istekla. */
static bool takeOpenOffer(LoadTrader* t, LoadOffer* offer) {
    EnterCriticalSection(&t->lock);
    const size_t count = t->open.size();
    if (count > 0) {
        const size_t index = nextRandom(t, static_cast<uint32_t>(count));
        *offer = t->open[index];
        t->open[index] = t->open[count - 1];
        t->open.removeLast();
    }
    LeaveCriticalSection(&t->lock);
    return count > 0;
}

/* Salje povlacenja dok ih ne bude target ili dok ima potvrdjenih ponuda. false = veza je pukla. */
static bool sendCancels(LoadTrader* t, int target) {
    LoadOffer offer;
    while (t->cancelsSent < target && takeOpenOffer(t, &offer)) {
        if (!Client_CancelOffer(&t->connection, offer.hour, offer.offerId)) return false;
        ++t->cancelsSent;
    }
    return true;
}

static void waitReplies(LoadTrader* t) {
    const ULONGLONG deadline = GetTickCount64() + REPLY_TIMEOUT_MS;
    while (t->replies < t->offersSent + t->cancelsSent && Client_IsConnected(&t->connection) &&
           GetTickCount64() < deadline) {
        Sleep(1);
    }
}

static DWORD WINAPI senderThread(LPVOID param) {
    LoadTrader* t = static_cast<LoadTrader*>(param);
    const LoadConfig* config = t->config;
    WaitForSingleObject(t->startEvent, INFINITE);
    const ULONGLONG start = GetTickCount64();
    for (int i = 0; i < t->offers; ++i) {
        const ULONGLONG due = start + static_cast<ULONGLONG>(config->durationMs) * i / t->offers;
        const ULONGLONG now = GetTickCount64();
        if (now < due) Sleep(static_cast<DWORD>(due - now));

        const uint8_t side = nextRandom(t, 2) ? SIDE_BUY : SIDE_SELL;
        const uint8_t hour = static_cast<uint8_t>(nextRandom(t, PROTOCOL_HOURS_PER_DAY));
        const uint64_t price = PRICE_LOW_CENTS + nextRandom(t, PRICE_RANGE_CENTS);
        const uint64_t quantity = QUANTITY_STEP_KWH * (1 + nextRandom(t, QUANTITY_STEPS));
        if (!Client_SubmitOffer(&t->connection, side, hour, price, quantity)) return 0;
        ++t->offersSent;
        /* Udeo p u svim zahtevima znaci p/(100-p) povlacenja po ponudi. */
        if (!sendCancels(t, t->offersSent * config->cancelPercent / (100 - config->cancelPercent))) return 0;
    }
    /* Povlacenja koja su cekala potvrdu ponude. */
    waitReplies(t);
    sendCancels(t, t->offers * config->cancelPercent / (100 - config->cancelPercent));
    waitReplies(t);
    return 0;
}

/* Oslobadja sve sto je Load_Start napravio. */
static void releaseAll(LoadGenerator* load) {
    for (int i = 0; i < load->connected; ++i) {
        Client_Disconnect(&load->traders[i].connection);
        DeleteCriticalSection(&load->traders[i].lock);
    }
    delete[] load->traders;
    if (load->startEvent) CloseHandle(load->startEvent);
    load->traders = 0;
    load->startEvent = 0;
    load->connected = 0;
}

bool Load_Start(LoadGenerator* load, const LoadConfig* config) {
    if (config->traders < 1 || config->traders > LOAD_MAX_TRADERS || config->offers < config->traders ||
        config->cancelPercent < 0 || config->cancelPercent > 50) return false;
    load->config = *config;
    load->connected = 0;
    load->sendMs = 0;
    load->traders = new (std::nothrow) LoadTrader[config->traders]();
    load->startEvent = CreateEventW(0, TRUE, FALSE, 0);
    bool ok = load->traders && load->startEvent;
    for (int i = 0; ok && i < config->traders; ++i) {
        LoadTrader* t = &load->traders[i];
        t->config = &load->config;
        t->startEvent = load->startEvent;
        t->offers = config->offers / config->traders + (i < config->offers % config->traders ? 1 : 0);
        t->random = (config->seed + static_cast<uint32_t>(i) + 1) * 2654435761u;
        if (t->random == 0) t->random = 1;
        InitializeCriticalSection(&t->lock);
        ok = Client_Connect(&t->connection, config->ip, config->port, static_cast<uint32_t>(i + 1), onMessage, t);
        if (ok) ++load->connected;
        else DeleteCriticalSection(&t->lock);
    }
    if (!ok) releaseAll(load);
    return ok;
}

void Load_Send(LoadGenerator* load) {
    for (int i = 0; i < load->connected; ++i) {
        load->traders[i].sender = CreateThread(0, 0, senderThread, &load->traders[i], 0, 0);
    }
    const ULONGLONG start = GetTickCount64();
    SetEvent(load->startEvent);
    for (int i = 0; i < load->connected; ++i) {
        LoadTrader* t = &load->traders[i];
        if (!t->sender) continue; /* njegove ponude nisu poslate, pa Load_Succeeded vraca false */
        WaitForSingleObject(t->sender, INFINITE);
        CloseHandle(t->sender);
        t->sender = 0;
    }
    load->sendMs = static_cast<unsigned int>(GetTickCount64() - start);
}

bool Load_WaitAllHours(LoadGenerator* load, unsigned int timeoutMs) {
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    for (int i = 0; i < load->connected; ++i) {
        while (load->traders[i].hourResults < PROTOCOL_HOURS_PER_DAY) {
            if (GetTickCount64() >= deadline) return false;
            Sleep(10);
        }
    }
    return true;
}

bool Load_WaitQuiet(LoadGenerator* load, unsigned int quietMs, unsigned int timeoutMs) {
    const ULONGLONG start = GetTickCount64();
    ULONGLONG lastChange = start;
    LONGLONG previous = -1;
    while (GetTickCount64() - start < timeoutMs) {
        LONGLONG total = 0;
        for (int i = 0; i < load->connected; ++i) total += load->traders[i].messages;
        if (total != previous) {
            previous = total;
            lastChange = GetTickCount64();
        }
        else if (GetTickCount64() - lastChange >= quietMs) return true;
        Sleep(10);
    }
    return false;
}

void Load_Finish(LoadGenerator* load, LoadResult* result) {
    *result = {};
    LatencyStats ack, trade;
    for (int i = 0; i < load->connected; ++i) {
        LoadTrader* t = &load->traders[i];
        if (!Client_IsConnected(&t->connection)) ++result->lostConnections;
        Client_Disconnect(&t->connection); /* posle ovoga prijemna nit vise ne menja brojace */
        result->offersSent += t->offersSent;
        result->cancelsSent += t->cancelsSent;
        result->accepted += t->accepted;
        result->cancelled += t->cancelled;
        result->trades += t->trades;
        result->unanswered += t->offersSent + t->cancelsSent - static_cast<int>(t->replies);
        for (int code = 0; code < LOAD_ERROR_CODES; ++code) result->errors[code] += t->errors[code];
        Latency_Merge(&ack, &t->ackLatency);
        Latency_Merge(&trade, &t->tradeLatency);
    }
    result->sendMs = load->sendMs;
    result->memoryError = ack.memoryError || trade.memoryError;
    result->ack = Latency_Summarize(&ack);
    result->trade = Latency_Summarize(&trade);
    releaseAll(load);
}

bool Load_Succeeded(const LoadConfig* config, const LoadResult* result) {
    return result->offersSent == config->offers && result->unanswered == 0 && result->lostConnections == 0 &&
        result->errors[ERR_ALREADY_LOGGED_IN] == 0 && result->errors[ERR_NOT_LOGGED_IN] == 0 && !result->memoryError;
}

void Load_Print(const LoadResult* result) {
    printf("Poslato: %d ponuda i %d povlacenja za %u.%03u s\n", result->offersSent, result->cancelsSent,
           result->sendMs / 1000, result->sendMs % 1000);
    printf("Prihvaceno ponuda: %d, povuceno: %d, primljeno TRADE_EXEC: %d\n",
           result->accepted, result->cancelled, result->trades);
    for (int code = 1; code < LOAD_ERROR_CODES; ++code) {
        if (result->errors[code]) {
            printf("Greska %d (%s): %d\n", code, ErrorCode_Text(static_cast<uint16_t>(code)), result->errors[code]);
        }
    }
    printf("Bez odgovora: %d, prekinutih veza: %d\n", result->unanswered, result->lostConnections);
    if (result->memoryError) printf("Nema memorije za sve uzorke, latencija nije potpuna\n");
    Latency_Print("Latencija OFFER_ACK", &result->ack);
    Latency_Print("Latencija TRADE_EXEC", &result->trade);
}
