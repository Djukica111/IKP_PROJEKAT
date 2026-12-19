#include "Sender.h"
#include "ServerGlobals.h"
#include "Sessions.h"

static bool isShuttingDown() {
    return WaitForSingleObject(g_shutdownEvent, 0) != WAIT_TIMEOUT;
}

DWORD WINAPI SenderThread(LPVOID) {
    OutgoingData out;
    const HANDLE events[2] = { g_shutdownEvent, Sessions_OutboxEvent() }; /* gasenje ima prednost */
    while (WaitForMultipleObjects(2, events, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
        /* Jedan signal moze da znaci vise poruka, pa se redovi prazne do kraja. */
        while (!isShuttingDown() && Sessions_TakeOutgoing(&out)) {
            const NetResult result = sendAll(out.sock, reinterpret_cast<const char*>(out.data), out.length);
            Sessions_FinishSend(out.sessionIndex, result == NET_OK);
        }
    }
    return 0;
}
