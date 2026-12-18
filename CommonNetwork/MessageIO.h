#pragma once
/*
 * MessageIO.h
 * Okvirovanje poruka protokola na TCP toku: zaglavlje (6 B) + telo.
 *
 *  - buildMessage: pravi kompletan okvir u baferu (koristi ga server za OutboxQueue,
 *    gde se poruka serijalizuje odmah, a salje kasnije iz Notification Sender niti).
 *  - sendMessage / recvMessage: blokirajuce slanje/prijem jedne poruke (klijent).
 *  - parseFrame: prepoznaje kompletnu poruku u baferu delimicno primljenih bajtova
 *    (server, select() petlja koja cita koliko god je stiglo).
 */

#include <stdint.h>
#include "Network.h"
#include "Protocol.h"

/* Najveca moguca velicina celog okvira (zaglavlje + najvece telo). */
#define PROTOCOL_MAX_FRAME_SIZE (PROTOCOL_HEADER_SIZE + PROTOCOL_MAX_BODY_SIZE)

/* Rezultat parseFrame. */
enum FrameStatus {
    FRAME_INCOMPLETE = 0, /* u baferu jos nema cele poruke - treba primiti jos bajtova */
    FRAME_OK         = 1, /* na pocetku bafera je cela, ispravna poruka */
    FRAME_INVALID    = 2  /* zaglavlje krsi protokol - vezu treba prekinuti */
};

/*
 * Pravi kompletan okvir poruke (zaglavlje + telo) u baferu `out`.
 * Parametri: msgType - MsgType; flags - PROTOCOL_FLAG_*; body - serijalizovano telo;
 *            bodyLen - duzina tela; out - bafer od najmanje PROTOCOL_HEADER_SIZE + bodyLen B.
 * Povratna vrednost: ukupna duzina okvira u bajtovima.
 */
int buildMessage(uint8_t msgType, uint8_t flags, const uint8_t* body, uint32_t bodyLen, uint8_t* out);

/*
 * Salje jednu poruku (zaglavlje + telo) jednim pozivom sendAll.
 * Parametri: kao kod buildMessage, plus sock - povezan soket. bodyLen <= PROTOCOL_MAX_BODY_SIZE.
 * Povratna vrednost: rezultat sendAll, ili NET_BAD_MESSAGE ako je telo preveliko.
 */
NetResult sendMessage(SOCKET sock, uint8_t msgType, uint8_t flags, const uint8_t* body, uint32_t bodyLen);

/*
 * Blokirajuce prima jednu poruku: prvo zaglavlje, proverava ga, pa tacno payload_length bajtova tela.
 * Parametri: sock - povezan soket; header - izlaz, procitano zaglavlje;
 *            body - izlaz, bafer od najmanje PROTOCOL_MAX_BODY_SIZE B.
 * Povratna vrednost: NET_OK, NET_CLOSED, NET_TIMEOUT, NET_ERROR ili NET_BAD_MESSAGE.
 */
NetResult recvMessage(SOCKET sock, MsgHeader* header, uint8_t* body);

/*
 * Proverava da li se na pocetku bafera nalazi kompletna poruka.
 * Parametri: buf - primljeni bajtovi; len - broj bajtova u baferu;
 *            header - izlaz, zaglavlje (popunjeno kad je FRAME_OK);
 *            frameLen - izlaz, ukupna duzina poruke (zaglavlje + telo) kad je FRAME_OK.
 * Povratna vrednost: FRAME_OK, FRAME_INCOMPLETE ili FRAME_INVALID.
 * Telo poruke tada pocinje na buf + PROTOCOL_HEADER_SIZE.
 */
FrameStatus parseFrame(const uint8_t* buf, int len, MsgHeader* header, int* frameLen);
