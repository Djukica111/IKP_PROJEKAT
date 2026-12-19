#pragma once
/*
 * RequestHandler.h
 * Obrada poruka klijenta u Acceptor niti: LOGIN se zavrsava odmah, a SUBMIT_OFFER i CANCEL_OFFER
 * dobijaju redni broj i idu u kruzni bafer za radne niti (poglavlja 2.2 i 2.3).
 */

#include <stdint.h>
#include "Protocol.h"

/*
 * Funkcija tipa MessageHandler (Acceptor.h). Parametar context je RingBuffer* za zahteve.
 *
 *  - LOGIN: uspeh se ne potvrdjuje, a neuspeh vraca ERROR_MSG sa ref_id 0.
 *  - SUBMIT_OFFER i CANCEL_OFFER: trader_id se uzima iz sesije, nikad iz poruke.
 *    Pre prijave se vraca ERR_NOT_LOGGED_IN (ref_id je client_ts_us, odnosno offer_id).
 *  - Poruke koje salje samo server krse protokol.
 *
 * Ako je kruzni bafer pun, ceka da radne niti oslobode mesto.
 * Povratna vrednost: false ako vezu treba prekinuti.
 */
bool RequestHandler_Process(int sessionIndex, const MsgHeader* header, const uint8_t* body, void* ringBuffer);
