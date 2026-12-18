#pragma once

#include "Market.h"

/* Interna veza izmedju lifecycle-a i niti trzisne logike. */
MarketEngine* Market_GetEngine();
const MarketConfig* Market_GetConfig();
