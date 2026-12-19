#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "NotifyRecorder.h"
#include "../ExchangeServer/Notify.h"

static const int MAX_RECORDS = 65536;
static NotifyRecord g_records[MAX_RECORDS];
static int g_count = 0;
static int g_replies = 0;
static bool g_overflow = false;
static SRWLOCK g_lock = SRWLOCK_INIT;

static void addRecord(const NotifyRecord* record) {
    AcquireSRWLockExclusive(&g_lock);
    if (g_count < MAX_RECORDS) g_records[g_count++] = *record;
    else g_overflow = true;
    if (record->type == MSG_OFFER_ACK || record->type == MSG_ERROR) ++g_replies;
    ReleaseSRWLockExclusive(&g_lock);
}

void Recorder_Reset() {
    AcquireSRWLockExclusive(&g_lock);
    g_count = 0;
    g_replies = 0;
    g_overflow = false;
    ReleaseSRWLockExclusive(&g_lock);
}

int Recorder_Count(uint8_t type) {
    AcquireSRWLockShared(&g_lock);
    int found = 0;
    for (int i = 0; i < g_count; ++i) if (type == 0 || g_records[i].type == type) ++found;
    ReleaseSRWLockShared(&g_lock);
    return found;
}

bool Recorder_Get(uint8_t type, int n, NotifyRecord* out) {
    bool found = false;
    AcquireSRWLockShared(&g_lock);
    for (int i = 0; i < g_count && !found; ++i) {
        if (g_records[i].type == type && n-- == 0) {
            *out = g_records[i];
            found = true;
        }
    }
    ReleaseSRWLockShared(&g_lock);
    return found;
}

bool Recorder_WaitReplies(int count, unsigned int timeoutMs) {
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    while (true) {
        AcquireSRWLockShared(&g_lock);
        const int replies = g_replies;
        ReleaseSRWLockShared(&g_lock);
        if (replies >= count) return true;
        if (GetTickCount64() >= deadline) return false;
        Sleep(5);
    }
}

const NotifyRecord* Recorder_Data() { return g_records; }

bool Recorder_Overflowed() { return g_overflow; }

void Notify_OfferAck(uint32_t trader_id, const OfferAckMsg* m) {
    NotifyRecord record = {};
    record.type = MSG_OFFER_ACK;
    record.traderId = trader_id;
    record.ack = *m;
    addRecord(&record);
}

void Notify_TradeExec(uint32_t trader_id, const TradeExecMsg* m, bool is_taker) {
    NotifyRecord record = {};
    record.type = MSG_TRADE_EXEC;
    record.traderId = trader_id;
    record.isTaker = is_taker;
    record.trade = *m;
    addRecord(&record);
}

void Notify_OfferExpired(uint32_t trader_id, const OfferExpiredMsg* m) {
    NotifyRecord record = {};
    record.type = MSG_OFFER_EXPIRED;
    record.traderId = trader_id;
    record.expired = *m;
    addRecord(&record);
}

void Notify_Error(uint32_t trader_id, uint16_t code, uint64_t ref_id) {
    NotifyRecord record = {};
    record.type = MSG_ERROR;
    record.traderId = trader_id;
    record.error.error_code = code;
    record.error.ref_id = ref_id;
    addRecord(&record);
}

void Notify_HourResultAll(const HourResultMsg* m) {
    NotifyRecord record = {};
    record.type = MSG_HOUR_RESULT;
    record.result = *m;
    addRecord(&record);
}
