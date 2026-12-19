#pragma once
/*
 * MessageFormat.h
 * Pretvaranje poruka servera u citljiv tekst za konzolni klijent.
 */

#include <stdint.h>
#include "Protocol.h"

/* Dovoljno za najduzu poruku, ukljucujuci '\0'. */
#define MESSAGE_TEXT_SIZE 256

/* Objasnjenje koda greske (ErrorCode) za korisnika. */
const char* ErrorCode_Text(uint16_t code);

/*
 * Pravi jednu liniju teksta bez znaka za novi red, npr.
 * "TRANSAKCIJA #9: prodato 10.000 MWh po 48.00 EUR/MWh, ponuda 77, sat 5, preostalo 5.000 MWh".
 * Parametri: body - telo duzine header->payload_length; text - bafer od MESSAGE_TEXT_SIZE B.
 * Povratna vrednost: false za poruku koju server ne salje klijentu ili neispravno telo.
 */
bool Message_Format(const MsgHeader* header, const uint8_t* body, char* text);
