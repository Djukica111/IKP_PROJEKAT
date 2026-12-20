/*
 * TraderClient - konzolni klijent jednog trgovca i generator opterecenja.
 *
 * Upotreba: TraderClient <trader_id> [ip] [port]
 *           TraderClient load <trgovaca> <ponuda> <trajanje_s> [ip] [port]
 *   trader_id  jedinstveni broj trgovca, veci od 0
 *   ip         IPv4 adresa servera (podrazumevano 127.0.0.1)
 *   port       TCP port servera (podrazumevano 27015)
 *   trgovaca   broj trgovaca koji istovremeno salju, 1-100
 *   ponuda     ukupan broj ponuda; jos oko 10% zahteva su povlacenja
 *   trajanje_s na koliko sekundi se slanje rasporedjuje; 0 = sto brze
 * Komande se unose na tastaturi (help za uputstvo), a obavestenja ispisuje prijemna nit.
 */
#include "ClientConnection.h"
#include "ClientCommand.h"
#include "LoadGenerator.h"
#include "MessageFormat.h"
#include "../ExchangeServer/CommandReader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const DWORD COMMAND_POLL_MS = 50;
static const int LOAD_CANCEL_PERCENT = 10;
static const unsigned long LOAD_MAX_OFFERS = 1000000;
static const unsigned long LOAD_MAX_DURATION_S = 3600;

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

/* Cita ceo broj iz argumenta. Vraca false ako zapis nije ispravan ili je van opsega minimum..maximum. */
static bool parseNumber(const char* text, unsigned long minimum, unsigned long maximum, unsigned long* value) {
    if (*text < '0' || *text > '9') return false; /* strtoul prihvata i '-' */
    char* end = 0;
    const unsigned long long number = _strtoui64(text, &end, 10);
    *value = static_cast<unsigned long>(number);
    return *end == '\0' && number >= minimum && number <= maximum;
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

/* Pokrece generator opterecenja. Vraca izlazni kod programa. */
static int runLoad(const LoadConfig* config) {
    LoadGenerator load;
    LoadResult result;
    if (!Load_Start(&load, config)) {
        printf("Greska: trgovci nisu povezani na %s:%u\n", config->ip, config->port);
        return 1;
    }
    printf("Povezano trgovaca: %d. Slanje %d ponuda...\n", config->traders, config->offers);
    Load_Send(&load);
    Load_Finish(&load, &result);
    Load_Print(&result);
    return Load_Succeeded(config, &result) ? 0 : 1;
}

/* Rad jednog trgovca sa konzole. Vraca izlazni kod programa. */
static int runTrader(const char* ip, unsigned long port, unsigned long traderId) {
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
    }
    /* consoleHandler se ne uklanja: pri zatvaranju prozora on ceka kraj main-a, a uklanjanje bi cekalo njega. */
    const HANDLE stopEvent = g_stopEvent;
    g_stopEvent = 0;
    if (stopEvent) CloseHandle(stopEvent);
    return exitCode;
}

int main(int argc, char** argv) {
    const bool loadMode = argc > 1 && strcmp(argv[1], "load") == 0;
    const int next = loadMode ? 5 : 2; /* prvi neobavezan argument */
    unsigned long traderId = 0, traders = 0, offers = 0, duration = 0, port = 27015;
    bool valid = argc >= next && argc <= next + 2;
    if (valid && loadMode) {
        valid = parseNumber(argv[2], 1, LOAD_MAX_TRADERS, &traders) &&
            parseNumber(argv[3], traders, LOAD_MAX_OFFERS, &offers) &&
            parseNumber(argv[4], 0, LOAD_MAX_DURATION_S, &duration);
    }
    else if (valid) valid = parseNumber(argv[1], 1, 0xFFFFFFFFUL, &traderId);
    if (valid && argc > next + 1) valid = parseNumber(argv[next + 1], 1, 65535, &port);
    if (!valid) {
        printf("Upotreba: TraderClient <trader_id> [ip] [port]\n"
               "          TraderClient load <trgovaca 1-%d> <ponuda> <trajanje_s> [ip] [port]\n", LOAD_MAX_TRADERS);
        return 1;
    }
    if (!initWinsock()) {
        printf("Greska: WinSock nije pokrenut\n");
        return 1;
    }

    const char* ip = argc > next ? argv[next] : "127.0.0.1";
    int exitCode;
    if (loadMode) {
        const LoadConfig config = { ip, static_cast<unsigned short>(port), static_cast<int>(traders),
            static_cast<int>(offers), LOAD_CANCEL_PERCENT, duration * 1000, 1, 0 };
        exitCode = runLoad(&config);
    }
    else exitCode = runTrader(ip, port, traderId);
    cleanupWinsock();
    return exitCode;
}
