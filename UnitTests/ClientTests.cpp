#include "ClientTests.h"
#include "TestFramework.h"
#include "MessageIO.h"
#include "Serialization.h"
#include "Domain.h"
#include "../TraderClient/ClientCommand.h"
#include "../TraderClient/ClientConnection.h"

static const unsigned short TEST_PORT = 27995;

static volatile LONG g_received;
static volatile LONGLONG g_lastOffer;

static void recordMessage(const MsgHeader* header, const uint8_t* body, void* context) {
    OfferAckMsg ack = {};
    if (context == &g_received && header->msg_type == MSG_OFFER_ACK &&
        deserializeOfferAck(body, static_cast<int>(header->payload_length), &ack)) {
        InterlockedExchange64(&g_lastOffer, static_cast<LONGLONG>(ack.offer_id));
        InterlockedIncrement(&g_received);
    }
}

static bool waitForMessages(LONG count) {
    for (int i = 0; i < 400 && g_received < count; ++i) Sleep(5);
    return g_received == count;
}

/* Povezuje klijenta i vraca serversku stranu veze, posle provere LOGIN poruke. */
static SOCKET connectPair(SOCKET listenSocket, ClientConnection* client, uint32_t trader) {
    TEST_CHECK(Client_Connect(client, "127.0.0.1", TEST_PORT, trader, recordMessage, const_cast<LONG*>(&g_received)));
    SOCKET server = accept(listenSocket, 0, 0);
    setRecvTimeout(server, 2000);
    MsgHeader header = {};
    uint8_t body[PROTOCOL_MAX_BODY_SIZE];
    LoginMsg login = {};
    TEST_CHECK(recvMessage(server, &header, body) == NET_OK && header.msg_type == MSG_LOGIN);
    TEST_CHECK(deserializeLogin(body, static_cast<int>(header.payload_length), &login) && login.trader_id == trader);
    return server;
}

static void sendAck(SOCKET server, uint64_t offerId) {
    const OfferAckMsg ack = { offerId, 3, OFFER_STATUS_ACTIVE, 0 };
    uint8_t body[BODY_SIZE_OFFER_ACK];
    const int length = serializeOfferAck(&ack, body);
    TEST_CHECK(sendMessage(server, MSG_OFFER_ACK, 0, body, static_cast<uint32_t>(length)) == NET_OK);
}

static void testConnection(SOCKET listenSocket) {
    ClientConnection client;
    g_received = 0;
    SOCKET server = connectPair(listenSocket, &client, 42);
    TEST_CHECK(Client_IsConnected(&client));
    for (uint64_t i = 1; i <= 100; ++i) sendAck(server, i);
    TEST_CHECK(waitForMessages(100) && g_lastOffer == 100);

    /* Server prekida vezu: prijemna nit se zavrsava i klijent to vidi. */
    closeSocketSafe(&server);
    TEST_CHECK(WaitForSingleObject(client.receiver, 2000) == WAIT_OBJECT_0);
    TEST_CHECK(!Client_IsConnected(&client));
    Client_Disconnect(&client);
    Client_Disconnect(&client); /* ponovljen poziv je bezopasan */
    TEST_CHECK(client.sock == INVALID_SOCKET && client.receiver == 0);

    /* Klijent prekida vezu, a server ne odgovara: nit ipak mora da se zavrsi. */
    server = connectPair(listenSocket, &client, 43);
    Client_Disconnect(&client);
    TEST_CHECK(!Client_IsConnected(&client));
    closeSocketSafe(&server);

    /* Neispravna poruka servera prekida vezu. */
    server = connectPair(listenSocket, &client, 44);
    const char garbage[PROTOCOL_HEADER_SIZE] = { 1, 2, 3, 4, 5, 6 };
    TEST_CHECK(sendAll(server, garbage, sizeof(garbage)) == NET_OK);
    TEST_CHECK(WaitForSingleObject(client.receiver, 2000) == WAIT_OBJECT_0);
    Client_Disconnect(&client);
    closeSocketSafe(&server);
}

static void testRequests(SOCKET listenSocket) {
    ClientConnection client;
    MsgHeader header = {};
    uint8_t body[PROTOCOL_MAX_BODY_SIZE];
    SubmitOfferMsg offer = {};
    CancelOfferMsg cancel = {};
    SOCKET server = connectPair(listenSocket, &client, 42);

    const uint64_t before = Client_TimestampUs();
    TEST_CHECK(Client_SubmitOffer(&client, SIDE_SELL, 23, 5025, 15500));
    TEST_CHECK(recvMessage(server, &header, body) == NET_OK && header.msg_type == MSG_SUBMIT_OFFER);
    TEST_CHECK(deserializeSubmitOffer(body, static_cast<int>(header.payload_length), &offer));
    TEST_CHECK(offer.side == SIDE_SELL && offer.hour == 23 && offer.price_cents == 5025 && offer.qty_kwh == 15500);
    TEST_CHECK(offer.client_ts_us >= before && offer.client_ts_us <= Client_TimestampUs());

    TEST_CHECK(Client_CancelOffer(&client, 23, 987));
    TEST_CHECK(recvMessage(server, &header, body) == NET_OK && header.msg_type == MSG_CANCEL_OFFER);
    TEST_CHECK(deserializeCancelOffer(body, static_cast<int>(header.payload_length), &cancel));
    TEST_CHECK(cancel.hour == 23 && cancel.offer_id == 987);

    closeSocketSafe(&server);
    Client_Disconnect(&client);
    TEST_CHECK(!Client_CancelOffer(&client, 1, 1)); /* posle prekida slanje ne uspeva */

    /* QPC je u mikrosekundama. */
    const uint64_t start = Client_TimestampUs();
    Sleep(50);
    const uint64_t elapsed = Client_TimestampUs() - start;
    TEST_CHECK(elapsed > 40000 && elapsed < 1000000);
}

static ClientCommand parse(const char* text) {
    ClientCommand command;
    ClientCommand_Parse(text, &command);
    return command;
}

static void testCommands() {
    ClientCommand c = parse("buy 13 50.25 15.5");
    TEST_CHECK(c.type == CLIENT_SUBMIT && c.side == SIDE_BUY && c.hour == 13);
    TEST_CHECK(c.priceCents == 5025 && c.qtyKwh == 15500 && c.error == 0);
    c = parse("  SELL\t0  48   0,001 ");
    TEST_CHECK(c.type == CLIENT_SUBMIT && c.side == SIDE_SELL && c.hour == 0);
    TEST_CHECK(c.priceCents == 4800 && c.qtyKwh == 1);
    c = parse("buy 1 10000 1000"); /* najvece dozvoljene vrednosti */
    TEST_CHECK(c.type == CLIENT_SUBMIT && c.priceCents == MAX_PRICE_CENTS && c.qtyKwh == MAX_QUANTITY_KWH);
    c = parse("cancel 7 18446744073709551615");
    TEST_CHECK(c.type == CLIENT_CANCEL && c.hour == 7 && c.offerId == UINT64_MAX);
    TEST_CHECK(parse("help").type == CLIENT_HELP && parse("exit").type == CLIENT_EXIT);

    const char* invalid[] = {
        "", "   ", "kupi 1 2 3", "buy", "buy 1 50", "buy 1 50 10 5", "buy 24 50 10", "buy -1 50 10",
        "buy 1 0 10", "buy 1 50 0", "buy 1 50.255 10", "buy 1 50 1.0005", "buy 1 50. 10", "buy 1 .5 10",
        "buy 1 5x 10", "buy 1 1.2.3 10", "buy 1 10000.01 10", "buy 1 50 1000.001",
        "buy 1 99999999999999999999999 10", "cancel 1", "cancel 1 0", "cancel 1 abc",
        "cancel 1 18446744073709551616", "exit 1"
    };
    for (int i = 0; i < static_cast<int>(sizeof(invalid) / sizeof(invalid[0])); ++i) {
        c = parse(invalid[i]);
        TEST_CHECK(c.type == CLIENT_INVALID && c.error != 0);
    }
}

void runClientTests() {
    TEST_CHECK(initWinsock());
    SOCKET listenSocket = createListenSocket(TEST_PORT, 4);
    TEST_CHECK(listenSocket != INVALID_SOCKET);
    TEST_SECTION("Klijent: prijava, prijem i prekid veze");
    testConnection(listenSocket);
    TEST_SECTION("Klijent: slanje i povlacenje ponude");
    testRequests(listenSocket);
    closeSocketSafe(&listenSocket);

    TEST_SECTION("Klijent: citanje komandi");
    testCommands();

    ClientConnection client;
    TEST_CHECK(!Client_Connect(&client, "127.0.0.1", TEST_PORT, 1, recordMessage, 0)); /* server ne radi */
    TEST_CHECK(!Client_Connect(&client, "nije-adresa", TEST_PORT, 1, recordMessage, 0));
    cleanupWinsock();
}
