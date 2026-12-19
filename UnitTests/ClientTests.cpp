#include "ClientTests.h"
#include "TestFramework.h"
#include "MessageIO.h"
#include "Serialization.h"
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

void runClientTests() {
    TEST_CHECK(initWinsock());
    SOCKET listenSocket = createListenSocket(TEST_PORT, 4);
    TEST_CHECK(listenSocket != INVALID_SOCKET);
    TEST_SECTION("Klijent: prijava, prijem i prekid veze");
    testConnection(listenSocket);
    closeSocketSafe(&listenSocket);

    ClientConnection client;
    TEST_CHECK(!Client_Connect(&client, "127.0.0.1", TEST_PORT, 1, recordMessage, 0)); /* server ne radi */
    TEST_CHECK(!Client_Connect(&client, "nije-adresa", TEST_PORT, 1, recordMessage, 0));
    cleanupWinsock();
}
