/*
 * TraderClient - konzolni klijent jednog trgovca.
 *
 * Upotreba: TraderClient <trader_id> [ip] [port]
 *   trader_id  jedinstveni broj trgovca, veci od 0
 *   ip         IPv4 adresa servera (podrazumevano 127.0.0.1)
 *   port       TCP port servera (podrazumevano 27015)
 * Komande se unose na tastaturi (help za uputstvo), a obavestenja ispisuje prijemna nit.
 */
#include "ClientConnection.h"
#include "ClientCommand.h"
#include "MessageFormat.h"
#include "../ExchangeServer/CommandReader.h"
#include <stdio.h>
#include <stdlib.h>

static const DWORD COMMAND_POLL_MS = 50;

/* Postavlja ga Ctrl+C; glavna nit zatim uredno zatvara vezu. */
static HANDLE g_stopEvent = 0;

static BOOL WINAPI consoleHandler(DWORD event) {
    SetEvent(g_stopEvent);
    /* Pri zatvaranju prozora proces se gasi cim se ova funkcija vrati, pa se ovde ceka kraj main-a. */
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) Sleep(INFINITE);
    return TRUE;
}

static void printMessage(const MsgHeader* header, const uint8_t* body, void*) {
    char text[MESSAGE_TEXT_SIZE];
    if (Message_Format(header, body, text)) printf("%s\n", text);
}

/* Cita ceo broj iz argumenta. Vraca false ako zapis nije ispravan ili je van opsega 1..maximum. */
static bool parseNumber(const char* text, unsigned long maximum, unsigned long* value) {
    if (*text < '0' || *text > '9') return false; /* strtoul prihvata i '-' */
    char* end = 0;
    const unsigned long long number = _strtoui64(text, &end, 10);
    *value = static_cast<unsigned long>(number);
    return *end == '\0' && number >= 1 && number <= maximum;
}

/* Izvrsava jednu komandu. Vraca false kada klijent treba da se zaustavi. */
static bool execute(ClientConnection* connection, const char* line) {
    ClientCommand command;
    ClientCommand_Parse(line, &command);
    switch (command.type) {
    case CLIENT_SUBMIT:
        return Client_SubmitOffer(connection, command.side, command.hour, command.priceCents, command.qtyKwh);
    case CLIENT_CANCEL:
        return Client_CancelOffer(connection, command.hour, command.offerId);
    case CLIENT_HELP:
        printf("%s", CLIENT_COMMAND_HELP);
        return true;
    case CLIENT_EXIT:
        return false;
    default:
        printf("%s\n", command.error);
        return true;
    }
}

/* Obradjuje komande do izlaza, kraja ulaza, Ctrl+C ili prekida veze. */
static void runCommands(ClientConnection* connection) {
    CommandReader reader;
    char line[COMMAND_MAX_LENGTH];
    CommandReader_Init(&reader, GetStdHandle(STD_INPUT_HANDLE));
    const HANDLE events[2] = { g_stopEvent, connection->receiver };
    while (WaitForMultipleObjects(2, events, FALSE, COMMAND_POLL_MS) == WAIT_TIMEOUT) {
        CommandStatus status;
        while ((status = CommandReader_Poll(&reader, line)) == COMMAND_READY) {
            if (!execute(connection, line)) return;
        }
        if (status == COMMAND_END) return;
    }
}

int main(int argc, char** argv) {
    unsigned long traderId = 0;
    unsigned long port = 27015;
    const char* ip = argc > 2 ? argv[2] : "127.0.0.1";
    if (argc < 2 || argc > 4 || !parseNumber(argv[1], 0xFFFFFFFFUL, &traderId) ||
        (argc > 3 && !parseNumber(argv[3], 65535, &port))) {
        printf("Upotreba: TraderClient <trader_id> [ip] [port]\n");
        return 1;
    }
    if (!initWinsock()) {
        printf("Greska: WinSock nije pokrenut\n");
        return 1;
    }

    int exitCode = 1;
    ClientConnection connection;
    g_stopEvent = CreateEventW(0, TRUE, FALSE, 0);
    if (!g_stopEvent) {
        printf("Greska: klijent nije pokrenut\n");
    }
    else if (!Client_Connect(&connection, ip, static_cast<unsigned short>(port), traderId, printMessage, 0)) {
        printf("Greska: server %s:%lu nije dostupan\n", ip, port);
    }
    else {
        SetConsoleCtrlHandler(consoleHandler, TRUE);
        printf("Povezan na %s:%lu kao trgovac %lu. Unesite help za uputstvo.\n", ip, port, traderId);
        runCommands(&connection);
        if (Client_IsConnected(&connection)) exitCode = 0;
        else printf("Veza sa serverom je prekinuta\n");
        Client_Disconnect(&connection);
        SetConsoleCtrlHandler(consoleHandler, FALSE);
    }
    if (g_stopEvent) CloseHandle(g_stopEvent);
    cleanupWinsock();
    return exitCode;
}
