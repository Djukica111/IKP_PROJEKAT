#include "Scenarios.h"
#include "TestServer.h"
#include "TestTrader.h"
#include "../TraderClient/LoadGenerator.h"
#include "../UnitTests/TestFramework.h"

static const unsigned short TEST_PORT = 27996;
static const int NEVER = 3600; /* sati se ne zatvaraju tokom testa */

static TestTrader g_a, g_b, g_c;

/* Povezuje trgovce 1, 2 i 3 na server. */
static bool connectAll() {
    const bool connected = Trader_Connect(&g_a, TEST_PORT, 1) && Trader_Connect(&g_b, TEST_PORT, 2) &&
        Trader_Connect(&g_c, TEST_PORT, 3);
    TEST_CHECK(connected);
    return connected;
}

static void disconnectAll() {
    Trader_Disconnect(&g_a);
    Trader_Disconnect(&g_b);
    Trader_Disconnect(&g_c);
}

void runConnectionTests() {
    TEST_SECTION("Mreza: prijava i gasenje servera sa povezanim klijentima");
    TestServer server;
    TraderMessage m = {};
    const bool started = TestServer_Start(&server, TEST_PORT, NEVER, NEVER);
    TEST_CHECK(started);
    if (!started) return;
    if (connectAll()) {
        TEST_CHECK(Trader_Submit(&g_a, SIDE_BUY, 0, 5000, 1) != 0); /* prijava je uspela */
        TEST_CHECK(Trader_Submit(&g_a, SIDE_BUY, 24, 5000, 1) == 0);
        TEST_CHECK(Trader_Wait(&g_a, MSG_ERROR, 0, &m) && m.error.error_code == ERR_INVALID_REQUEST);

        /* Isti trgovac preko druge veze: prijava i svaki zahtev se odbijaju. */
        static TestTrader duplicate;
        TEST_CHECK(Trader_Connect(&duplicate, TEST_PORT, 1));
        TEST_CHECK(Trader_Wait(&duplicate, MSG_ERROR, 0, &m) && m.error.error_code == ERR_ALREADY_LOGGED_IN);
        TEST_CHECK(Trader_Cancel(&duplicate, 0, 1) == ERR_NOT_LOGGED_IN);
        Trader_Disconnect(&duplicate);

        TEST_CHECK(TestServer_Stop(&server));
        TEST_CHECK(WaitForSingleObject(g_a.connection.receiver, 2000) == WAIT_OBJECT_0);
        TEST_CHECK(WaitForSingleObject(g_b.connection.receiver, 2000) == WAIT_OBJECT_0);
        disconnectAll();
    }
    else TestServer_Stop(&server);
}

/* Ceka n-tu transakciju trgovca i proverava sva polja koja klijent dobija. Vraca tx_id. */
static uint64_t checkTrade(TestTrader* trader, int n, uint64_t offerId, uint8_t side, uint8_t hour,
                           uint64_t price, uint64_t qty, uint64_t remaining, bool taker) {
    TraderMessage m = {};
    TEST_CHECK(Trader_Wait(trader, MSG_TRADE_EXEC, n, &m));
    TEST_CHECK(m.trade.offer_id == offerId && m.trade.side == side && m.trade.hour == hour);
    TEST_CHECK(m.trade.exec_price_cents == price && m.trade.exec_qty_kwh == qty);
    TEST_CHECK(m.trade.remaining_qty_kwh == remaining && m.isTaker == taker);

    /* client_ts_us u transakciji je isti kao u potvrdi te ponude. */
    TraderMessage ack = {};
    bool found = false;
    for (int i = 0; i < Trader_Count(trader, MSG_OFFER_ACK) && !found; ++i) {
        found = Trader_Wait(trader, MSG_OFFER_ACK, i, &ack) && ack.ack.offer_id == offerId &&
            ack.ack.status == OFFER_STATUS_ACTIVE;
    }
    TEST_CHECK(found && m.trade.client_ts_us != 0 && m.trade.client_ts_us == ack.ack.client_ts_us);
    return m.trade.tx_id;
}

/* BUY 10 MWh @ 50 i SELL 10 MWh @ 50: jedna transakcija, obe knjige prazne. */
static void scenario1() {
    const uint8_t hour = 1;
    const uint64_t buy = Trader_Submit(&g_a, SIDE_BUY, hour, 5000, 10000);
    const uint64_t sell = Trader_Submit(&g_b, SIDE_SELL, hour, 5000, 10000);
    TEST_CHECK(buy != 0 && sell > buy);
    const uint64_t txA = checkTrade(&g_a, 0, buy, SIDE_BUY, hour, 5000, 10000, 0, false);
    const uint64_t txB = checkTrade(&g_b, 0, sell, SIDE_SELL, hour, 5000, 10000, 0, true);
    TEST_CHECK(txA == txB && txA != 0);
    TEST_CHECK(Trader_Cancel(&g_a, hour, buy) == ERR_OFFER_NOT_FOUND); /* ispunjene su uklonjene */
    TEST_CHECK(Trader_Cancel(&g_b, hour, sell) == ERR_OFFER_NOT_FOUND);
}

/* SELL 15 MWh @ 48 ceka, BUY 10 MWh @ 52: cena maker-a, ostaje 5 MWh. Zatim povlacenje ostatka. */
static void scenarios2And4() {
    const uint8_t hour = 2;
    const uint64_t sell = Trader_Submit(&g_a, SIDE_SELL, hour, 4800, 15000);
    const uint64_t buy = Trader_Submit(&g_b, SIDE_BUY, hour, 5200, 10000);
    checkTrade(&g_a, 1, sell, SIDE_SELL, hour, 4800, 10000, 5000, false);
    checkTrade(&g_b, 1, buy, SIDE_BUY, hour, 4800, 10000, 0, true);

    TEST_CHECK(Trader_Cancel(&g_b, hour, sell) == ERR_UNAUTHORIZED_CANCEL);
    TEST_CHECK(Trader_Cancel(&g_a, hour, sell) == ERR_NONE);
    TEST_CHECK(Trader_Cancel(&g_a, hour, sell) == ERR_OFFER_NOT_FOUND);

    /* Povucena ponuda se vise ne uparuje. */
    const uint64_t late = Trader_Submit(&g_b, SIDE_BUY, hour, 5200, 1000);
    TEST_CHECK(late != 0 && Trader_Cancel(&g_b, hour, late) == ERR_NONE);
}

/* BUY 30 MWh prolazi kroz tri SELL ponude, od najjeftinije ka najskupljoj. */
static void scenario3() {
    const uint8_t hour = 3;
    const int before = Trader_Count(&g_c, MSG_TRADE_EXEC);
    const uint64_t dear = Trader_Submit(&g_a, SIDE_SELL, hour, 5100, 10000);
    const uint64_t cheap = Trader_Submit(&g_b, SIDE_SELL, hour, 4900, 10000);
    const uint64_t middle = Trader_Submit(&g_a, SIDE_SELL, hour, 5000, 10000);
    const uint64_t buy = Trader_Submit(&g_c, SIDE_BUY, hour, 5500, 30000);
    checkTrade(&g_c, before, buy, SIDE_BUY, hour, 4900, 10000, 20000, true);
    checkTrade(&g_c, before + 1, buy, SIDE_BUY, hour, 5000, 10000, 10000, true);
    checkTrade(&g_c, before + 2, buy, SIDE_BUY, hour, 5100, 10000, 0, true);
    checkTrade(&g_b, 2, cheap, SIDE_SELL, hour, 4900, 10000, 0, false);
    checkTrade(&g_a, 2, middle, SIDE_SELL, hour, 5000, 10000, 0, false);
    checkTrade(&g_a, 3, dear, SIDE_SELL, hour, 5100, 10000, 0, false);
}

void runTradingScenarios() {
    TestServer server;
    const bool started = TestServer_Start(&server, TEST_PORT, NEVER, NEVER);
    TEST_CHECK(started);
    if (!started) return;
    if (connectAll()) {
        TEST_SECTION("Mreza: scenario 1, tacno poklapanje");
        scenario1();
        TEST_SECTION("Mreza: scenariji 2 i 4, delimicno ispunjenje i povlacenje");
        scenarios2And4();
        TEST_SECTION("Mreza: scenario 3, visestruko uparivanje");
        scenario3();
        /* Svako dobija samo svoje poruke, i nijednu viska. */
        TEST_CHECK(Trader_Count(&g_a, MSG_TRADE_EXEC) == 4 && Trader_Count(&g_b, MSG_TRADE_EXEC) == 3);
        TEST_CHECK(Trader_Count(&g_c, MSG_TRADE_EXEC) == 3 && Trader_Count(&g_c, 0) == 4);
        disconnectAll();
    }
    TEST_CHECK(TestServer_Stop(&server));
}

/* Svi povezani trgovci dobijaju isti n-ti HOUR_RESULT. */
static void checkHourResult(int n, uint8_t hour, uint64_t quantity, uint64_t price) {
    TestTrader* traders[3] = { &g_a, &g_b, &g_c };
    for (int i = 0; i < 3; ++i) {
        TraderMessage m = {};
        TEST_CHECK(Trader_Wait(traders[i], MSG_HOUR_RESULT, n, &m, 6000));
        TEST_CHECK(m.result.hour == hour && m.result.total_qty_kwh == quantity && m.result.avg_price_cents == price);
    }
}

void runCloseScenario() {
    TEST_SECTION("Mreza: scenario 5, zatvaranje sata sa deltaT = 3 s");
    TestServer server;
    const bool started = TestServer_Start(&server, TEST_PORT, 3, 3);
    TEST_CHECK(started);
    if (!started) return;
    if (connectAll()) {
        /* Sat 0: 3 @ 5000 i 2 @ 5001, prosek 5000,4 se zaokruzuje na 5000; ostaje 4 kWh. */
        TEST_CHECK(Trader_Submit(&g_a, SIDE_SELL, 0, 5000, 3) != 0);
        TEST_CHECK(Trader_Submit(&g_a, SIDE_SELL, 0, 5001, 2) != 0);
        const uint64_t buy = Trader_Submit(&g_b, SIDE_BUY, 0, 5100, 9);
        /* Sat 1: 1 @ 5000 i 1 @ 5001, prosek 5000,5 se zaokruzuje na 5001. */
        TEST_CHECK(Trader_Submit(&g_a, SIDE_SELL, 1, 5000, 1) != 0);
        TEST_CHECK(Trader_Submit(&g_a, SIDE_SELL, 1, 5001, 1) != 0);
        TEST_CHECK(Trader_Submit(&g_b, SIDE_BUY, 1, 5001, 2) != 0);

        checkHourResult(0, 0, 5, 5000);
        const ULONGLONG firstClosed = GetTickCount64();
        TraderMessage m = {};
        TEST_CHECK(Trader_Wait(&g_b, MSG_OFFER_EXPIRED, 0, &m));
        TEST_CHECK(m.expired.offer_id == buy && m.expired.hour == 0 && m.expired.unfulfilled_qty_kwh == 4);

        /* Zakasneli zahtevi za zatvoren sat. */
        TEST_CHECK(Trader_Submit(&g_a, SIDE_SELL, 0, 5000, 1) == 0);
        TEST_CHECK(Trader_Wait(&g_a, MSG_ERROR, 0, &m) && m.error.error_code == ERR_MARKET_CLOSED);
        TEST_CHECK(m.error.ref_id != 0); /* client_ts_us odbijene ponude */
        TEST_CHECK(Trader_Cancel(&g_b, 0, buy) == ERR_MARKET_CLOSED);

        checkHourResult(1, 1, 2, 5001);
        const ULONGLONG interval = GetTickCount64() - firstClosed;
        TEST_CHECK(interval > 2500 && interval < 3500);
        checkHourResult(2, 2, 0, 0); /* sat bez transakcija */
        TEST_CHECK(Trader_Count(&g_a, MSG_OFFER_EXPIRED) == 0 && Trader_Count(&g_b, MSG_OFFER_EXPIRED) == 1);
        disconnectAll();
    }
    TEST_CHECK(TestServer_Stop(&server));
}

void runDisconnectScenario() {
    TEST_SECTION("Mreza: prekid veze, ponude ostaju i ponovna prijava");
    const uint8_t hour = 4;
    TestServer server;
    const bool started = TestServer_Start(&server, TEST_PORT, NEVER, NEVER);
    TEST_CHECK(started);
    if (!started) return;
    if (connectAll()) {
        const uint64_t sell = Trader_Submit(&g_a, SIDE_SELL, hour, 4800, 10000);

        /* Klijent "puca": veza se prekida bez urednog zatvaranja (RST). */
        const linger reset = { 1, 0 };
        setsockopt(g_a.connection.sock, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&reset), sizeof(reset));
        closesocket(g_a.connection.sock);
        g_a.connection.sock = INVALID_SOCKET;
        Trader_Disconnect(&g_a);
        Sleep(200); /* server primecuje prekid */

        /* Ponuda odsutnog trgovca se i dalje uparuje. */
        const uint64_t buy = Trader_Submit(&g_b, SIDE_BUY, hour, 4800, 4000);
        checkTrade(&g_b, 0, buy, SIDE_BUY, hour, 4800, 4000, 0, true);

        /* Posle ponovne prijave trgovac i dalje upravlja svojom ponudom, bez starih obavestenja. */
        TEST_CHECK(Trader_Connect(&g_a, TEST_PORT, 1));
        TEST_CHECK(Trader_Cancel(&g_c, hour, sell) == ERR_UNAUTHORIZED_CANCEL);
        TEST_CHECK(Trader_Cancel(&g_a, hour, sell) == ERR_NONE);
        TEST_CHECK(Trader_Count(&g_a, 0) == 1);
        disconnectAll();
    }
    TEST_CHECK(TestServer_Stop(&server));
}

void runLoadGeneratorTests() {
    TEST_SECTION("Mreza: generator opterecenja");
    LoadConfig config = { "127.0.0.1", TEST_PORT, 7, 900, 10, 0, 1, 0 };
    LoadGenerator load;
    LoadResult result;
    TEST_CHECK(!Load_Start(&load, &config)); /* server ne radi */

    TestServer server;
    const bool started = TestServer_Start(&server, TEST_PORT, NEVER, NEVER);
    TEST_CHECK(started);
    if (!started) return;
    config.traders = LOAD_MAX_TRADERS + 1;
    TEST_CHECK(!Load_Start(&load, &config));
    config.traders = 7;

    /* Broj ponuda nije deljiv brojem trgovaca; ostatak se rasporedjuje. */
    bool connected = Load_Start(&load, &config);
    TEST_CHECK(connected);
    if (connected) {
        Load_Send(&load);
        Load_Finish(&load, &result);
        TEST_CHECK(Load_Succeeded(&config, &result));
        TEST_CHECK(result.offersSent == 900 && result.accepted == 900 && result.ack.count == 900);
        TEST_CHECK(result.cancelsSent >= 90 && result.cancelsSent <= 100); /* 10% svih zahteva */
        TEST_CHECK(result.cancelled > 0);
        TEST_CHECK(result.cancelled + result.errors[ERR_OFFER_NOT_FOUND] == result.cancelsSent);
        TEST_CHECK(result.trades > 0 && result.trade.count > 0);
        TEST_CHECK(result.ack.minUs <= result.ack.averageUs && result.ack.p95Us <= result.ack.maxUs);
    }

    /* Slanje rasporedjeno na 1 s, pa gasenje servera pre kraja generatora. */
    Sleep(200); /* server primecuje prekid prethodnih veza */
    config.offers = 70;
    config.durationMs = 1000;
    connected = Load_Start(&load, &config);
    TEST_CHECK(connected);
    if (connected) {
        Load_Send(&load);
        TEST_CHECK(load.sendMs >= 850 && load.sendMs < 2000);
    }
    TEST_CHECK(TestServer_Stop(&server));
    if (connected) {
        WaitForSingleObject(load.traders[6].connection.receiver, 2000);
        Load_Finish(&load, &result);
        TEST_CHECK(result.offersSent == 70 && result.unanswered == 0);
        TEST_CHECK(result.lostConnections > 0 && !Load_Succeeded(&config, &result));
    }
}
