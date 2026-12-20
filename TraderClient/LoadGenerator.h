#pragma once
/*
 * LoadGenerator.h
 * Generator opterecenja za stress testove (poglavlje 5.3). Svaki trgovac ima svoju TCP vezu,
 * nit za slanje i nit za prijem. Upotreba: Load_Start, Load_Send, po potrebi Load_WaitAllHours i
 * Load_WaitQuiet, pa Load_Finish.
 */

#include "ClientConnection.h"
#include "Evaluator.h"
#include "LatencyStats.h"

#define LOAD_MAX_TRADERS 100   /* server prima najvise 127 sesija */
#define LOAD_ERROR_CODES 7     /* ErrorCode 0..6 */

struct LoadConfig {
    const char* ip;
    unsigned short port;
    int traders;               /* 1..LOAD_MAX_TRADERS; koriste trader_id od 1 do traders */
    int offers;                /* ukupno za sve trgovce */
    int cancelPercent;         /* udeo povlacenja u svim zahtevima, 0..50 */
    unsigned int durationMs;   /* na koliko se rasporedjuje slanje; 0 = sto brze */
    uint32_t seed;             /* isti seed daje iste ponude; redosled na serveru zavisi od niti */
    Evaluator* evaluator;      /* dobija sve TRADE_EXEC i HOUR_RESULT poruke; moze 0 */
};

struct LoadOffer {
    uint8_t hour;
    uint64_t offerId;
};

struct LoadTrader {
    ClientConnection connection;
    const LoadConfig* config;
    HANDLE startEvent;         /* zajednicki za sve trgovce */
    HANDLE sender;
    uint32_t random;
    int offers;                /* koliko ponuda salje ovaj trgovac */

    /* Nit za slanje; ostali citaju tek kada ona zavrsi. */
    int offersSent;
    int cancelsSent;

    /* Prijemna nit; ostali citaju tek posle prekida veze, osim volatile polja. */
    volatile LONG replies;     /* odgovori na zahteve; svaki zahtev dobija tacno jedan */
    volatile LONG hourResults; /* broj primljenih HOUR_RESULT poruka */
    volatile LONG messages;    /* sve primljene poruke */
    int accepted;
    int cancelled;
    int trades;
    int errors[LOAD_ERROR_CODES];
    LatencyStats ackLatency;
    LatencyStats tradeLatency;

    CRITICAL_SECTION lock;     /* stiti open */
    DynamicArray<LoadOffer> open; /* potvrdjene ponude koje jos nisu povlacene */
};

struct LoadGenerator {
    LoadConfig config;
    LoadTrader* traders;
    int connected;             /* broj pripremljenih trgovaca */
    HANDLE startEvent;
    unsigned int sendMs;       /* trajanje slanja */
};

struct LoadResult {
    int offersSent;
    int cancelsSent;
    int accepted;
    int cancelled;
    int trades;                /* primljene TRADE_EXEC poruke, po dve za svaku transakciju */
    int errors[LOAD_ERROR_CODES];
    int unanswered;            /* zahtevi bez odgovora */
    int lostConnections;       /* veze koje je prekinuo server ili mreza */
    unsigned int sendMs;
    bool memoryError;          /* nije bilo memorije za sve uzorke latencije */
    LatencySummary ack;
    LatencySummary trade;
};

/*
 * Povezuje i prijavljuje sve trgovce.
 * Povratna vrednost: false za neispravnu konfiguraciju ili neuspelu vezu; tada je sve oslobodjeno.
 */
bool Load_Start(LoadGenerator* load, const LoadConfig* config);

/*
 * Svi trgovci istovremeno salju svoje ponude i povlacenja. Vraca se kada stignu svi odgovori,
 * kada se veze prekinu ili posle najvise 30 s cekanja na odgovore.
 */
void Load_Send(LoadGenerator* load);

/* Ceka da svaki trgovac dobije HOUR_RESULT za sva 24 sata. Vraca false ako istekne timeoutMs. */
bool Load_WaitAllHours(LoadGenerator* load, unsigned int timeoutMs);

/* Ceka da quietMs ne stigne nijedna poruka. Vraca false ako istekne timeoutMs. */
bool Load_WaitQuiet(LoadGenerator* load, unsigned int quietMs, unsigned int timeoutMs);

/* Prekida sve veze, sabira rezultate u result i oslobadja memoriju. */
void Load_Finish(LoadGenerator* load, LoadResult* result);

/* true ako su sve ponude poslate i prijavljene, na sve je stigao odgovor i nijedna veza nije pukla. */
bool Load_Succeeded(const LoadConfig* config, const LoadResult* result);

/* Ispisuje rezultat. */
void Load_Print(const LoadResult* result);
