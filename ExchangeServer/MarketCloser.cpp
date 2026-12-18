#include "MarketRuntime.h"
#include "ServerGlobals.h"

namespace {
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
        engine->closeHour(hour);
    }
    return 0;
}
