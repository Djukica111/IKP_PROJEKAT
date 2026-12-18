#include "Network.h"
#include "RingBuffer.h"
#include "ServerGlobals.h"
#include "Market.h"
#include "Notify.h"
#include <stdio.h>

int main() {
    if (!initWinsock()) {
        printf("WinSock greska\n");
        return 1;
    }
    printf("WinSock radi\n");
    cleanupWinsock();
    return 0;
}
