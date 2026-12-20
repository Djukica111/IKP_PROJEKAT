#include "Scenarios.h"
#include "TestServer.h"
#include "TestTrader.h"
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
