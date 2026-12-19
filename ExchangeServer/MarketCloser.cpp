#include "MarketRuntime.h"
#include "ServerGlobals.h"
#include "Notify.h"

namespace {
/* Ceka do zadatog trenutka. Vraca false ako je u medjuvremenu pokrenuto gasenje. */
bool WaitUntil(ULONGLONG deadlineMs) {
    while (true) {
        const ULONGLONG nowMs = GetTickCount64();
        if (nowMs >= deadlineMs) return true;

        const ULONGLONG remainingMs = deadlineMs - nowMs;
        const DWORD waitMs = remainingMs > 0xFFFFFFFEULL
            ? 0xFFFFFFFEUL : static_cast<DWORD>(remainingMs);
        const DWORD result = WaitForSingleObject(g_shutdownEvent, waitMs);
        if (result == WAIT_OBJECT_0 || result == WAIT_FAILED) return false;
    }
}

/* Zatvara sat, pa van hourLock-a salje OFFER_EXPIRED vlasnicima i HOUR_RESULT svima. */
void CloseHourAndNotify(MarketEngine* engine, unsigned int hour) {
    DynamicArray<Offer> expired;
    HourStatistics statistics = {};
    const EngineResult result = engine->closeHour(hour, &expired, &statistics);
    if (result != ENGINE_OK && result != ENGINE_MEMORY_ERROR) return;

    for (size_t i = 0; i < expired.size(); ++i) {
        OfferExpiredMsg message = {};
        message.offer_id = expired[i].offerId;
        message.hour = static_cast<uint8_t>(hour);
        message.unfulfilled_qty_kwh = expired[i].remainingQuantity;
        Notify_OfferExpired(static_cast<uint32_t>(expired[i].traderId), &message);
    }

    HourResultMsg message = {};
    message.hour = static_cast<uint8_t>(hour);
    message.total_qty_kwh = statistics.totalQuantity;
    message.avg_price_cents = statistics.averagePriceCents;
    Notify_HourResultAll(&message);
}
}

DWORD WINAPI MarketCloserThread(LPVOID) {
    MarketEngine* engine = Market_GetEngine();
    const MarketConfig* config = Market_GetConfig();
    if (!engine || !config || !g_shutdownEvent) return 0;

    const ULONGLONG startedMs = GetTickCount64();
    for (unsigned int hour = 0; hour < MarketEngine::HOUR_COUNT; ++hour) {
        const ULONGLONG deadlineMs = startedMs + config->firstCloseMs +
            static_cast<ULONGLONG>(hour) * config->hourIntervalMs;
        if (!WaitUntil(deadlineMs)) return 0;
        CloseHourAndNotify(engine, hour);
    }
    return 0;
}
