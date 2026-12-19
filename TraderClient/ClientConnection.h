#pragma once
/*
 * ClientConnection.h
 * Veza jednog trgovca sa serverom: konekcija, prijava i posebna nit za prijem poruka.
 * Koriste je konzolni klijent i generator opterecenja.
 */

#include <stdint.h>
#include "Network.h"
#include "Protocol.h"

/*
 * Poziva se iz prijemne niti za svaku primljenu poruku.
 * Parametri: body - telo duzine header->payload_length; context - vrednost iz Client_Connect.
 */
typedef void (*ClientMessageHandler)(const MsgHeader* header, const uint8_t* body, void* context);

struct ClientConnection {
    SOCKET sock;
    HANDLE receiver;            /* prijemna nit; signalizirana je kada se veza zavrsi */
    ClientMessageHandler handler;
    void* context;
};

/*
 * Povezuje se na server, pokrece prijemnu nit i salje LOGIN.
 * Server ne potvrdjuje uspesnu prijavu, a neuspesnu javlja porukom ERROR_MSG.
 * Povratna vrednost: false ako konekcija ili nit nisu uspostavljene; tada nema sta da se oslobadja.
 */
bool Client_Connect(ClientConnection* c, const char* ip, unsigned short port, uint32_t traderId,
                    ClientMessageHandler handler, void* context);

/*
 * Uredno zatvara vezu i ceka da se prijemna nit zavrsi. Bezbedno je pozvati je vise puta.
 * Ne sme da se poziva iz ClientMessageHandler funkcije.
 */
void Client_Disconnect(ClientConnection* c);

/*
 * Salje SUBMIT_OFFER sa trenutnom vremenskom oznakom (Client_TimestampUs).
 * Zahteve sme da salje samo jedna nit. Povratna vrednost: false ako slanje nije uspelo.
 */
bool Client_SubmitOffer(ClientConnection* c, uint8_t side, uint8_t hour, uint64_t priceCents, uint64_t qtyKwh);

/* Salje CANCEL_OFFER. Povratna vrednost: false ako slanje nije uspelo. */
bool Client_CancelOffer(ClientConnection* c, uint8_t hour, uint64_t offerId);

/* Vreme QPC brojaca u mikrosekundama; sluzi samo za merenje razlike na istom racunaru. */
uint64_t Client_TimestampUs();

/* Vraca false kada je veza prekinuta (server je ugasen ili je zatvorio vezu). */
bool Client_IsConnected(const ClientConnection* c);
