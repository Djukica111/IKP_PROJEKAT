#include "MarketRuntime.h"
#include "ServerGlobals.h"
#include <new>

namespace {
MarketEngine* g_marketEngine = 0;
MarketConfig g_marketConfig = {};
bool g_marketOwnsShutdownEvent = false;
}

bool Market_InitAll(const MarketConfig* cfg) {
    if (!cfg || g_marketEngine) return false;

    if (!g_shutdownEvent) {
        g_shutdownEvent = CreateEvent(0, TRUE, FALSE, 0);
        if (!g_shutdownEvent) return false;
        g_marketOwnsShutdownEvent = true;
    }

    MarketEngine* engine = new (std::nothrow) MarketEngine;
    if (!engine) {
        if (g_marketOwnsShutdownEvent) {
            CloseHandle(g_shutdownEvent);
            g_shutdownEvent = 0;
            g_marketOwnsShutdownEvent = false;
        }
        return false;
    }

    g_marketConfig = *cfg;
    g_marketEngine = engine;
    InterlockedExchange(&g_isRunning, 1);
    return true;
}

bool Market_GetSnapshot(unsigned int hour, MarketSnapshot* snapshot) {
    return g_marketEngine && g_marketEngine->getSnapshot(hour, snapshot) == ENGINE_OK;
}

void Market_DestroyAll() {
    delete g_marketEngine;
    g_marketEngine = 0;
    if (g_marketOwnsShutdownEvent) {
        CloseHandle(g_shutdownEvent);
        g_shutdownEvent = 0;
        g_marketOwnsShutdownEvent = false;
    }
}

MarketEngine* Market_GetEngine() {
    return g_marketEngine;
}

const MarketConfig* Market_GetConfig() {
    return g_marketEngine ? &g_marketConfig : 0;
}
