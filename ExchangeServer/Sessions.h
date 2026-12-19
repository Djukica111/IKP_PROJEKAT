#pragma once
/*
 * Sessions.h
 * TraderSessionMap: veza trader_id <-> soket i OutboxQueue za svaku konekciju (poglavlje 2.7).
 *
 * Ko sta radi:
 *  - Network I/O nit: Add, Login, Disconnect, Reap. Samo ona zatvara sokete.
 *  - Radne niti i Market Closer: preko Notify_* stavljaju poruke u redove.
 *  - Notification Sender: TakeOutgoing -> sendAll van svih brava -> FinishSend.
 *
 * Brave (uvek ovim redom): sessionLock, pa outboxLock jedne sesije.
 *  - sessionLock je SRWLOCK: slanje u redove ga uzima deljeno, a promena stanja ekskluzivno.
 *  - outboxLock stiti red i oznake slanja jedne sesije.
 *
 * Soket se zatvara tek u Reap, kada ga Sender vise ne koristi. Tako broj soketa ne moze da bude
 * dodeljen novom klijentu dok stara poruka jos ide na njega.
 */

#include <stdint.h>
#include "Network.h"

/* Najvise istovremenih konekcija: FD_SETSIZE (128) umanjen za listen soket. */
#define MAX_SESSIONS 127

/* Velicina bafera za jedno preuzimanje iz reda; u njega staje vise spojenih poruka. */
#define OUTGOING_BUFFER_SIZE 4096

/* Podaci koje Notification Sender dobija za jedno slanje. */
struct OutgoingData {
    int     sessionIndex;
    SOCKET  sock;
    int     length;                       /* broj bajtova u data */
    uint8_t data[OUTGOING_BUFFER_SIZE];   /* jedna ili vise celih poruka */
};

/* Priprema praznu tabelu i outboxEvent. Povratna vrednost: true pri uspehu. */
bool Sessions_Init();

/*
 * Zatvara sve sokete, brise redove i oslobadja brave i dogadjaj.
 * Poziva se tek kada su sve niti koje koriste sesije zavrsene.
 */
void Sessions_Destroy();

/*
 * Dodaje novu konekciju (jos nije prijavljena). Tabela preuzima vlasnistvo nad soketom.
 * Povratna vrednost: indeks sesije ili -1 ako je tabela puna; tada soket zatvara pozivalac.
 */
int Sessions_Add(SOCKET sock);

/*
 * Vezuje trgovca za sesiju.
 * Povratna vrednost: ERR_NONE; ERR_ALREADY_LOGGED_IN ako je sesija vec prijavljena ili je trgovac
 * povezan preko druge sesije; ERR_INVALID_REQUEST za trader_id 0 ili sesiju koja nije aktivna.
 */
uint16_t Sessions_Login(int index, uint32_t traderId);

/* Upisuje trader_id prijavljene sesije. Povratna vrednost: false ako sesija nije prijavljena. */
bool Sessions_GetTrader(int index, uint32_t* traderId);

/* Upisuje soket aktivne sesije (za select). Povratna vrednost: false ako sesija nije aktivna. */
bool Sessions_GetSocket(int index, SOCKET* sock);

/*
 * Oznacava sesiju kao DISCONNECTED, brise njen red i prekida vezu (shutdown), sto budi i
 * eventualno slanje u toku. Trgovac odmah moze ponovo da se prijavi preko nove konekcije.
 */
void Sessions_Disconnect(int index);

/*
 * Zatvara sokete prekinutih sesija koje Sender vise ne koristi i oslobadja njihova mesta.
 * Poziva je samo Network I/O nit, u svakoj iteraciji.
 */
void Sessions_Reap();

/* Broj aktivnih sesija (povezanih i prijavljenih). */
int Sessions_ActiveCount();

/* Stavlja celu poruku u red trgovca. Ako trgovac nije povezan, poruka se preskace. */
void Sessions_SendToTrader(uint32_t traderId, const uint8_t* frame, int length);

/* Stavlja celu poruku u red sesije, i pre prijave (npr. ERR_NOT_LOGGED_IN). */
void Sessions_SendToSession(int index, const uint8_t* frame, int length);

/* Stavlja celu poruku u redove svih prijavljenih trgovaca. */
void Sessions_Broadcast(const uint8_t* frame, int length);

/* Auto-reset dogadjaj koji se postavlja posle svakog dodavanja u neki red. */
HANDLE Sessions_OutboxEvent();

/*
 * Nalazi sledecu sesiju sa porukama (kruzno, da nijedna ne ceka predugo) i prazni deo njenog
 * reda u out. Sesija ostaje zauzeta dok se ne pozove FinishSend.
 * Povratna vrednost: false ako nema poruka za slanje.
 */
bool Sessions_TakeOutgoing(OutgoingData* out);

/* Zavrsava slanje zapoceto sa TakeOutgoing. success = false prekida vezu sa tim klijentom. */
void Sessions_FinishSend(int index, bool success);
