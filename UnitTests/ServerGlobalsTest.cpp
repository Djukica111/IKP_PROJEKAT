#include "../ExchangeServer/ServerGlobals.h"

volatile LONG g_isRunning = 1;
HANDLE g_shutdownEvent = 0;
