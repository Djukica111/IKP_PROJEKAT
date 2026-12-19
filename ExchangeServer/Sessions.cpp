#include "Sessions.h"
#include "FifoQueue.h"
#include "Protocol.h"

enum SessionState {
    SESSION_FREE = 0,      /* mesto u tabeli je slobodno */
    SESSION_CONNECTED,     /* povezan, jos nije poslao LOGIN */
    SESSION_LOGGED_IN,
    SESSION_DISCONNECTED   /* veza prekinuta, soket ceka na Reap */
};

struct Session {
    /* Stiti sessionLock. */
    SessionState state;
    SOCKET sock;
    uint32_t traderId;

    /* Stiti outboxLock (uz deljeni sessionLock) ili ekskluzivni sessionLock. */
    CRITICAL_SECTION outboxLock;
    FifoQueue outbox;
    bool sending;          /* Sender trenutno salje preko ovog soketa */
    bool outboxFailed;     /* poruka nije stala u memoriju; Reap prekida vezu */
};

static Session g_sessions[MAX_SESSIONS];
static SRWLOCK g_sessionLock = SRWLOCK_INIT;
static HANDLE g_outboxEvent = 0;
static int g_nextToSend = 0; /* koristi ga samo Sender nit */

static bool isActive(const Session* s) {
    return s->state == SESSION_CONNECTED || s->state == SESSION_LOGGED_IN;
}

static bool isValidIndex(int index) {
    return index >= 0 && index < MAX_SESSIONS;
}

/* Poziva se uz ekskluzivni sessionLock. */
static void disconnectLocked(Session* s) {
    if (!isActive(s)) return;
    s->state = SESSION_DISCONNECTED;
    FifoQueue_Clear(&s->outbox);
    shutdown(s->sock, SD_BOTH);
}

/* Poziva se uz bar deljeni sessionLock. Pozivalac posle otpustanja brave postavlja outboxEvent. */
static void enqueueLocked(Session* s, const uint8_t* frame, int length) {
    EnterCriticalSection(&s->outboxLock);
    if (!FifoQueue_Enqueue(&s->outbox, frame, static_cast<size_t>(length))) s->outboxFailed = true;
    LeaveCriticalSection(&s->outboxLock);
}

bool Sessions_Init() {
    g_outboxEvent = CreateEventW(0, FALSE, FALSE, 0);
    if (!g_outboxEvent) return false;
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        Session* s = &g_sessions[i];
        s->state = SESSION_FREE;
        s->sock = INVALID_SOCKET;
        s->traderId = 0;
        s->sending = false;
        s->outboxFailed = false;
        FifoQueue_Init(&s->outbox);
        InitializeCriticalSection(&s->outboxLock);
    }
    g_nextToSend = 0;
    return true;
}

void Sessions_Destroy() {
    if (!g_outboxEvent) return;
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        Session* s = &g_sessions[i];
        closeSocketSafe(&s->sock);
        FifoQueue_Clear(&s->outbox);
        DeleteCriticalSection(&s->outboxLock);
        s->state = SESSION_FREE;
    }
    CloseHandle(g_outboxEvent);
    g_outboxEvent = 0;
}

int Sessions_Add(SOCKET sock) {
    int index = -1;
    AcquireSRWLockExclusive(&g_sessionLock);
    for (int i = 0; i < MAX_SESSIONS && index < 0; ++i) {
        Session* s = &g_sessions[i];
        if (s->state != SESSION_FREE) continue;
        s->state = SESSION_CONNECTED;
        s->sock = sock;
        s->traderId = 0;
        s->sending = false;
        s->outboxFailed = false;
        index = i;
    }
    ReleaseSRWLockExclusive(&g_sessionLock);
    return index;
}

uint16_t Sessions_Login(int index, uint32_t traderId) {
    if (!isValidIndex(index) || traderId == 0) return ERR_INVALID_REQUEST;

    uint16_t result = ERR_NONE;
    AcquireSRWLockExclusive(&g_sessionLock);
    Session* s = &g_sessions[index];
    if (s->state == SESSION_LOGGED_IN) result = ERR_ALREADY_LOGGED_IN;
    else if (s->state != SESSION_CONNECTED) result = ERR_INVALID_REQUEST;
    for (int i = 0; i < MAX_SESSIONS && result == ERR_NONE; ++i) {
        if (g_sessions[i].state == SESSION_LOGGED_IN && g_sessions[i].traderId == traderId) {
            result = ERR_ALREADY_LOGGED_IN;
        }
    }
    if (result == ERR_NONE) {
        s->traderId = traderId;
        s->state = SESSION_LOGGED_IN;
    }
    ReleaseSRWLockExclusive(&g_sessionLock);
    return result;
}

bool Sessions_GetTrader(int index, uint32_t* traderId) {
    if (!isValidIndex(index)) return false;
    AcquireSRWLockShared(&g_sessionLock);
    const bool loggedIn = g_sessions[index].state == SESSION_LOGGED_IN;
    if (loggedIn) *traderId = g_sessions[index].traderId;
    ReleaseSRWLockShared(&g_sessionLock);
    return loggedIn;
}

bool Sessions_GetSocket(int index, SOCKET* sock) {
    if (!isValidIndex(index)) return false;
    AcquireSRWLockShared(&g_sessionLock);
    const bool active = isActive(&g_sessions[index]);
    if (active) *sock = g_sessions[index].sock;
    ReleaseSRWLockShared(&g_sessionLock);
    return active;
}

void Sessions_Disconnect(int index) {
    if (!isValidIndex(index)) return;
    AcquireSRWLockExclusive(&g_sessionLock);
    disconnectLocked(&g_sessions[index]);
    ReleaseSRWLockExclusive(&g_sessionLock);
}

void Sessions_Reap() {
    AcquireSRWLockExclusive(&g_sessionLock);
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        Session* s = &g_sessions[i];
        if (s->outboxFailed) disconnectLocked(s);
        if (s->state != SESSION_DISCONNECTED || s->sending) continue;
        closeSocketSafe(&s->sock);
        s->traderId = 0;
        s->outboxFailed = false;
        s->state = SESSION_FREE;
    }
    ReleaseSRWLockExclusive(&g_sessionLock);
}

int Sessions_ActiveCount() {
    int count = 0;
    AcquireSRWLockShared(&g_sessionLock);
    for (int i = 0; i < MAX_SESSIONS; ++i) if (isActive(&g_sessions[i])) ++count;
    ReleaseSRWLockShared(&g_sessionLock);
    return count;
}

void Sessions_SendToTrader(uint32_t traderId, const uint8_t* frame, int length) {
    bool queued = false;
    AcquireSRWLockShared(&g_sessionLock);
    for (int i = 0; i < MAX_SESSIONS && !queued; ++i) {
        Session* s = &g_sessions[i];
        if (s->state != SESSION_LOGGED_IN || s->traderId != traderId) continue;
        enqueueLocked(s, frame, length);
        queued = true;
    }
    ReleaseSRWLockShared(&g_sessionLock);
    if (queued) SetEvent(g_outboxEvent);
}

void Sessions_SendToSession(int index, const uint8_t* frame, int length) {
    if (!isValidIndex(index)) return;
    AcquireSRWLockShared(&g_sessionLock);
    const bool active = isActive(&g_sessions[index]);
    if (active) enqueueLocked(&g_sessions[index], frame, length);
    ReleaseSRWLockShared(&g_sessionLock);
    if (active) SetEvent(g_outboxEvent);
}

void Sessions_Broadcast(const uint8_t* frame, int length) {
    AcquireSRWLockShared(&g_sessionLock);
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        if (g_sessions[i].state == SESSION_LOGGED_IN) enqueueLocked(&g_sessions[i], frame, length);
    }
    ReleaseSRWLockShared(&g_sessionLock);
    SetEvent(g_outboxEvent);
}

HANDLE Sessions_OutboxEvent() {
    return g_outboxEvent;
}

bool Sessions_TakeOutgoing(OutgoingData* out) {
    out->length = 0;
    AcquireSRWLockShared(&g_sessionLock);
    for (int step = 0; step < MAX_SESSIONS && out->length == 0; ++step) {
        const int index = (g_nextToSend + step) % MAX_SESSIONS;
        Session* s = &g_sessions[index];
        if (!isActive(s)) continue;

        EnterCriticalSection(&s->outboxLock);
        int length = 0;
        /* Uzima cele poruke dok staju u bafer; sledeca koja ne staje ostaje u redu. */
        while (!s->sending && (length = FifoQueue_Dequeue(&s->outbox, out->data + out->length,
                   static_cast<size_t>(OUTGOING_BUFFER_SIZE - out->length))) > 0) {
            out->length += length;
        }
        if (out->length > 0) {
            s->sending = true;
            out->sessionIndex = index;
            out->sock = s->sock;
            g_nextToSend = (index + 1) % MAX_SESSIONS;
        }
        LeaveCriticalSection(&s->outboxLock);
    }
    ReleaseSRWLockShared(&g_sessionLock);
    return out->length > 0;
}

void Sessions_FinishSend(int index, bool success) {
    if (!isValidIndex(index)) return;
    AcquireSRWLockExclusive(&g_sessionLock);
    g_sessions[index].sending = false;
    if (!success) disconnectLocked(&g_sessions[index]);
    ReleaseSRWLockExclusive(&g_sessionLock);
}
