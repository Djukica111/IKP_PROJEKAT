#include "SessionTests.h"
#include "TestFramework.h"
#include "Protocol.h"
#include "../ExchangeServer/Sessions.h"

static const unsigned short TEST_PORT = 27992;
static SOCKET g_listen = INVALID_SOCKET;

/* Povezuje klijenta i dodaje serversku stranu u tabelu. Vraca indeks sesije. */
static int connectSession(SOCKET* client) {
    *client = connectToServer("127.0.0.1", TEST_PORT);
    TEST_CHECK(*client != INVALID_SOCKET);
    SOCKET server = accept(g_listen, 0, 0);
    TEST_CHECK(server != INVALID_SOCKET);
    setRecvTimeout(*client, 2000);
    return Sessions_Add(server);
}

static void testLogin() {
    SOCKET a, b, c;
    uint32_t trader = 0;
    const int first = connectSession(&a);
    const int second = connectSession(&b);
    TEST_CHECK(first >= 0 && second >= 0 && first != second);
    TEST_CHECK(Sessions_ActiveCount() == 2);
    TEST_CHECK(!Sessions_GetTrader(first, &trader));

    TEST_CHECK(Sessions_Login(first, 0) == ERR_INVALID_REQUEST);
    TEST_CHECK(Sessions_Login(first, 100) == ERR_NONE);
    TEST_CHECK(Sessions_GetTrader(first, &trader) && trader == 100);
    TEST_CHECK(Sessions_Login(first, 101) == ERR_ALREADY_LOGGED_IN);  /* drugi LOGIN iste sesije */
    TEST_CHECK(Sessions_Login(second, 100) == ERR_ALREADY_LOGGED_IN); /* trgovac vec povezan */
    TEST_CHECK(Sessions_Login(-1, 5) == ERR_INVALID_REQUEST);
    TEST_CHECK(Sessions_Login(MAX_SESSIONS, 5) == ERR_INVALID_REQUEST);

    /* Posle prekida isti trgovac moze odmah ponovo da se prijavi, i pre Reap. */
    Sessions_Disconnect(first);
    Sessions_Disconnect(first); /* ponovljen poziv je bezopasan */
    SOCKET ignored;
    TEST_CHECK(!Sessions_GetSocket(first, &ignored) && !Sessions_GetTrader(first, &trader));
    TEST_CHECK(Sessions_Login(second, 100) == ERR_NONE);

    Sessions_Reap();
    TEST_CHECK(Sessions_ActiveCount() == 1);
    TEST_CHECK(connectSession(&c) == first); /* oslobodjeno mesto se ponovo koristi */

    Sessions_Disconnect(first);
    Sessions_Disconnect(second);
    Sessions_Reap();
    TEST_CHECK(Sessions_ActiveCount() == 0);
    closeSocketSafe(&a);
    closeSocketSafe(&b);
    closeSocketSafe(&c);
}

/* Prekid veze dok je slanje u toku: soket ostaje otvoren sve do FinishSend. */
static void testDisconnectWhileSending() {
    static OutgoingData out;
    static OutgoingData other;
    SOCKET a;
    const int index = connectSession(&a);
    TEST_CHECK(Sessions_Login(index, 1) == ERR_NONE);
    const uint8_t data[4] = { 1, 2, 3, 4 };
    Sessions_SendToTrader(1, data, sizeof(data));
    TEST_CHECK(Sessions_TakeOutgoing(&out) && out.sessionIndex == index);

    Sessions_SendToTrader(1, data, sizeof(data));
    TEST_CHECK(!Sessions_TakeOutgoing(&other)); /* sesija je zauzeta */

    Sessions_Disconnect(index); /* brise i drugu poruku iz reda */
    Sessions_Reap();
    int type = 0;
    int size = sizeof(type);
    TEST_CHECK(getsockopt(out.sock, SOL_SOCKET, SO_TYPE, reinterpret_cast<char*>(&type), &size) == 0);

    const SOCKET old = out.sock;
    Sessions_FinishSend(index, false);
    Sessions_Reap();
    TEST_CHECK(getsockopt(old, SOL_SOCKET, SO_TYPE, reinterpret_cast<char*>(&type), &size) != 0);
    TEST_CHECK(!Sessions_TakeOutgoing(&other));
    closeSocketSafe(&a);
}

static void testTableFull() {
    /* Tabela ne koristi soket dok ga ne zatvori, pa su obicni nepovezani soketi dovoljni. */
    bool ok = true;
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        ok = ok && Sessions_Add(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)) == i;
    }
    TEST_CHECK(ok);
    SOCKET extra = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    TEST_CHECK(Sessions_Add(extra) == -1);
    closeSocketSafe(&extra);
    for (int i = 0; i < MAX_SESSIONS; ++i) Sessions_Disconnect(i);
    Sessions_Reap();
    TEST_CHECK(Sessions_ActiveCount() == 0);
}

void runSessionTests() {
    TEST_CHECK(initWinsock());
    g_listen = createListenSocket(TEST_PORT, 8);
    TEST_CHECK(g_listen != INVALID_SOCKET);
    TEST_CHECK(Sessions_Init());

    TEST_SECTION("Sesije: prijava, prekid i ponovna prijava");
    testLogin();
    TEST_SECTION("Sesije: prekid veze tokom slanja");
    testDisconnectWhileSending();
    TEST_SECTION("Sesije: puna tabela");
    testTableFull();

    /* Destroy zatvara i sesiju koja je ostala aktivna sa porukom u redu. */
    SOCKET a;
    TEST_CHECK(Sessions_Login(connectSession(&a), 1) == ERR_NONE);
    const uint8_t data[4] = { 1, 2, 3, 4 };
    Sessions_SendToTrader(1, data, sizeof(data));
    Sessions_Destroy();
    closeSocketSafe(&a);
    closeSocketSafe(&g_listen);
    cleanupWinsock();
}
