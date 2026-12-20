#pragma once
/*
 * TestTrader.h
 * Trgovac u integracionim testovima: prava veza klijenta (ClientConnection) koja pamti sve
 * primljene poruke. Redosled poruka razlicitog tipa nije garantovan, pa se uvek ceka
 * n-ta poruka odredjenog tipa.
 */

#include <stdint.h>
#include "../TraderClient/ClientConnection.h"

#define TRADER_MAX_MESSAGES 256

/* Primljena poruka; vazi samo clan koji odgovara polju type. */
struct TraderMessage {
    uint8_t type;
    bool isTaker;          /* TRADE_EXEC */
    OfferAckMsg ack;
    TradeExecMsg trade;
    HourResultMsg result;
    OfferExpiredMsg expired;
    ErrorMsg error;
};

struct TestTrader {
    ClientConnection connection;
    CRITICAL_SECTION lock;
    TraderMessage messages[TRADER_MAX_MESSAGES];
    int count;
};

/* Povezuje i prijavljuje trgovca. Povratna vrednost: false ako veza nije uspostavljena. */
bool Trader_Connect(TestTrader* trader, unsigned short port, uint32_t traderId);

/* Zatvara vezu i oslobadja bravu. */
void Trader_Disconnect(TestTrader* trader);

/* Broj do sada primljenih poruka datog tipa (type = 0: svih). */
int Trader_Count(TestTrader* trader, uint8_t type);

/* Ceka n-tu (od 0) poruku datog tipa, najvise timeoutMs. Vraca false ako nije stigla. */
bool Trader_Wait(TestTrader* trader, uint8_t type, int n, TraderMessage* message, unsigned int timeoutMs = 3000);

/* Salje ponudu i ceka potvrdu. Vraca offer_id, ili 0 ako ponuda nije prihvacena. */
uint64_t Trader_Submit(TestTrader* trader, uint8_t side, uint8_t hour, uint64_t priceCents, uint64_t qtyKwh);

/* Povlaci ponudu i ceka odgovor. Vraca ERR_NONE ili kod greske; 0xFFFF ako odgovora nema. */
uint16_t Trader_Cancel(TestTrader* trader, uint8_t hour, uint64_t offerId);
