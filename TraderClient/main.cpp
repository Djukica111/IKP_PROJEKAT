#include "Network.h"
#include <stdio.h>

int main() {
    if (!initWinsock()) {
        printf("WinSock greska\n");
        return 1;
    }
    printf("WinSock radi\n");
    WSACleanup();
    return 0;
}