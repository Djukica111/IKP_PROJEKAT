/*
 * ExchangeServer - server berze elektricne energije.
 *
 * Upotreba: ExchangeServer [port] [radne_niti] [T_close_0_s] [deltaT_s]
 *   port         TCP port (podrazumevano 27015)
 *   radne_niti   broj radnih niti, 1-16 (podrazumevano 4)
 *   T_close_0_s  posle koliko sekundi se zatvara sat 0 (podrazumevano 3600)
 *   deltaT_s     razmak izmedju zatvaranja uzastopnih sati (podrazumevano 3600)
 * Server se zaustavlja komandom "exit" ili sa Ctrl+C.
 * Kada postoji promenljiva okruzenja IKP_UMDH_PAUZA, server ceka Enter pre pravljenja i posle
 * oslobadjanja svih resursa, da bi se u tim trenucima snimila memorija (merenja/memorija.ps1).
 */
#include "Network.h"
#include "Acceptor.h"
#include "CommandReader.h"
#include "Market.h"
#include "RequestHandler.h"
#include "RingBuffer.h"
#include "Sender.h"
#include "ServerGlobals.h"
#include "Sessions.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

volatile LONG g_isRunning = 1;
HANDLE g_shutdownEvent = 0;

static const int MAX_WORKERS = 16;
static const DWORD COMMAND_POLL_MS = 50; /* koliko cesto se proverava tastatura */

struct ServerConfig {
    unsigned short port;
    int workerCount;
    MarketConfig market;
};

/* Cita ceo broj iz argumenta i proverava opseg. Vraca false za neispravan unos. */
static bool parseNumber(const char* text, long minimum, long maximum, long* value) {
    char* end = 0;
    *value = strtol(text, &end, 10);
    return end != text && *end == '\0' && *value >= minimum && *value <= maximum;
}

static bool parseArguments(int argc, char** argv, ServerConfig* config) {
    long values[4] = { 27015, 4, 3600, 3600 };
    const long minimum[4] = { 1, 1, 1, 1 };
    const long maximum[4] = { 65535, MAX_WORKERS, 86400, 86400 };
    if (argc > 5) return false;
    for (int i = 1; i < argc; ++i) {
        if (!parseNumber(argv[i], minimum[i - 1], maximum[i - 1], &values[i - 1])) return false;
    }
    config->port = static_cast<unsigned short>(values[0]);
    config->workerCount = static_cast<int>(values[1]);
    config->market.firstCloseMs = static_cast<uint64_t>(values[2]) * 1000;
    config->market.hourIntervalMs = static_cast<uint64_t>(values[3]) * 1000;
    return true;
}

/* Pokrece gasenje: sve niti cekaju na g_shutdownEvent. Bezbedno je pozvati je vise puta. */
static void requestShutdown() {
    InterlockedExchange(&g_isRunning, 0);
    SetEvent(g_shutdownEvent);
}

/* Windows poziva ovu funkciju u posebnoj niti za Ctrl+C, Ctrl+Break i zatvaranje prozora. */
static BOOL WINAPI consoleHandler(DWORD event) {
    requestShutdown();
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) {
        /* Posle povratka Windows odmah gasi proces; main se zavrsava ranije i prekida ovo cekanje. */
        Sleep(INFINITE);
    }
    return TRUE;
}

/* Ceka komandu "exit", kraj ulaza ili Ctrl+C. */
static void waitForShutdownRequest() {
    CommandReader reader;
    char command[COMMAND_MAX_LENGTH];
    CommandReader_Init(&reader, GetStdHandle(STD_INPUT_HANDLE));
    while (WaitForSingleObject(g_shutdownEvent, COMMAND_POLL_MS) == WAIT_TIMEOUT) {
        const CommandStatus status = CommandReader_Poll(&reader, command);
        if (status == COMMAND_END || (status == COMMAND_READY && strcmp(command, "exit") == 0)) return;
        if (status == COMMAND_READY) printf("Nepoznata komanda. Za zaustavljanje servera unesite: exit\n");
    }
}

/* Ceka Enter ako je ukljucen rezim merenja; inace ne radi nista. */
static void measurementPause(const char* name) {
    if (GetEnvironmentVariableA("IKP_UMDH_PAUZA", 0, 0) == 0) return;
    printf("PAUZA %s\n", name);
    fflush(stdout);
    int c;
    do { c = getchar(); } while (c != '\n' && c != EOF);
}

/* Pokrece niti, ceka komandu za zaustavljanje i ceka da se sve niti zavrse. */
static bool runThreads(const ServerConfig* config, RingBuffer* requests, AcceptorArgs* acceptor) {
    HANDLE threads[MAX_WORKERS + 3]; /* i Market Closer, Sender i Acceptor */
    DWORD count = 0;
    bool started = true;
    for (int i = 0; i < config->workerCount && started; ++i) {
        threads[count] = CreateThread(0, 0, WorkerThread, requests, 0, 0);
        started = threads[count] != 0;
        if (started) ++count;
    }
    if (started) {
        threads[count] = CreateThread(0, 0, MarketCloserThread, 0, 0, 0);
        started = threads[count] != 0;
        if (started) ++count;
    }
    if (started) {
        threads[count] = CreateThread(0, 0, SenderThread, 0, 0, 0);
        started = threads[count] != 0;
        if (started) ++count;
    }
    if (started) {
        threads[count] = CreateThread(0, 0, AcceptorThread, acceptor, 0, 0);
        started = threads[count] != 0;
        if (started) ++count;
    }

    if (started) {
        printf("Server slusa na portu %u, radnih niti: %d. Za zaustavljanje: exit ili Ctrl+C\n",
               config->port, config->workerCount);
        fflush(stdout);
        waitForShutdownRequest();
        printf("Zaustavljanje servera...\n");
    }
    requestShutdown();
    if (count > 0) WaitForMultipleObjects(count, threads, TRUE, INFINITE);
    for (DWORD i = 0; i < count; ++i) CloseHandle(threads[i]);
    return started;
}

int main(int argc, char** argv) {
    ServerConfig config;
    if (!parseArguments(argc, argv, &config)) {
        printf("Upotreba: ExchangeServer [port] [radne_niti 1-%d] [T_close_0_s] [deltaT_s]\n", MAX_WORKERS);
        return 1;
    }
    if (!initWinsock()) {
        printf("Greska: WinSock nije pokrenut\n");
        return 1;
    }

    /*
     * Redosled gasenja (2.8): niti su vec zavrsene, pa soketi, knjige ponuda, kruzni bafer i dogadjaj.
     * Svaki resurs se oslobadja samo ako je uspesno napravljen.
     */
    measurementPause("pre");
    bool ok = false;
    RingBuffer requests = {};
    AcceptorArgs acceptor = { INVALID_SOCKET, RequestHandler_Process, &requests };
    g_shutdownEvent = CreateEventW(0, TRUE, FALSE, 0);
    if (g_shutdownEvent) {
        SetConsoleCtrlHandler(consoleHandler, TRUE);
        if (RingBuffer_Init(&requests, RING_BUFFER_DEFAULT_CAPACITY, g_shutdownEvent)) {
            if (Market_InitAll(&config.market)) {
                if (Sessions_Init()) {
                    acceptor.listenSocket = createListenSocket(config.port, SOMAXCONN);
                    if (acceptor.listenSocket == INVALID_SOCKET) printf("Greska: port %u nije dostupan\n", config.port);
                    else ok = runThreads(&config, &requests, &acceptor);
                    closeSocketSafe(&acceptor.listenSocket);
                    Sessions_Destroy();
                }
                Market_DestroyAll();
            }
            RingBuffer_Destroy(&requests);
        }
        /*
         * consoleHandler se ne uklanja: pri zatvaranju prozora on jos ceka kraj main-a, a uklanjanje bi
         * cekalo njega. Posle ovoga SetEvent u njemu dobija 0 i ne radi nista.
         */
        const HANDLE shutdownEvent = g_shutdownEvent;
        g_shutdownEvent = 0;
        CloseHandle(shutdownEvent);
    }
    measurementPause("posle");
    cleanupWinsock();
    printf(ok ? "Server je uredno zaustavljen\n" : "Server nije pokrenut\n");
    return ok ? 0 : 1;
}
