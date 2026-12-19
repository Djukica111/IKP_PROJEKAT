#pragma once
/*
 * NotifyRecorder.h
 * Testna zamena za Notify_* funkcije: umesto slanja, pamti obavestenja da bi ih testovi proverili.
 */

#include <stdint.h>
#include "Protocol.h"

/* Jedno zabelezeno obavestenje; koristi se samo clan koji odgovara polju type. */
struct NotifyRecord {
    uint8_t  type;       /* MsgType */
    uint32_t traderId;   /* 0 za HOUR_RESULT (svima) */
    bool     isTaker;    /* TRADE_EXEC */
    OfferAckMsg     ack;
    TradeExecMsg    trade;
    OfferExpiredMsg expired;
    ErrorMsg        error;
    HourResultMsg   result;
};

/* Brise sva zabelezena obavestenja. */
void Recorder_Reset();

/* Broj zabelezenih obavestenja zadatog tipa (type = 0: svi tipovi). */
int Recorder_Count(uint8_t type);

/* Kopira n-to (od 0) obavestenje zadatog tipa. Vraca false ako ne postoji. */
bool Recorder_Get(uint8_t type, int n, NotifyRecord* out);

/* Ceka dok broj ACK i ERROR odgovora ne dostigne count. Vraca false posle isteka vremena. */
bool Recorder_WaitReplies(int count, unsigned int timeoutMs);

/* Svi zapisi, za prolaz bez brave kada niti vise ne rade. */
const NotifyRecord* Recorder_Data();

/* true ako je bafer zapisa bio pun i neko obavestenje je odbaceno. */
bool Recorder_Overflowed();
