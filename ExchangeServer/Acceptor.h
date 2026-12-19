#pragma once
/*
 * Acceptor.h
 * Acceptor & Network I/O nit (poglavlje 2.2): jedna nit sa select() prihvata konekcije i cita
 * poruke svih klijenata. Svaka sesija ima svoj prijemni bafer, pa klijent koji posalje pola
 * poruke ne zaustavlja ostale.
 */

#include <stdint.h>
#include "Network.h"
#include "Protocol.h"

/* Najduze cekanje u select(); toliko najvise kasni i reakcija na gasenje. */
#define ACCEPTOR_SELECT_TIMEOUT_MS 50

/* SO_SNDTIMEO na prihvacenim konekcijama: zastita Sender niti od sporog klijenta. */
#define CLIENT_SEND_TIMEOUT_MS 500

/*
 * Obradjuje jednu celu poruku sa ispravnim zaglavljem. Poziva se iz Acceptor niti.
 * Parametri: sessionIndex - sesija iz Sessions.h; body - telo duzine header->payload_length;
 *            context - vrednost iz AcceptorArgs.
 * Povratna vrednost: false ako vezu sa klijentom treba prekinuti.
 */
typedef bool (*MessageHandler)(int sessionIndex, const MsgHeader* header, const uint8_t* body, void* context);

/* Parametri niti; moraju da vaze dok se nit ne zavrsi. */
struct AcceptorArgs {
    SOCKET listenSocket;    /* zatvara ga pozivalac, posle zavrsetka niti */
    MessageHandler handler;
    void* context;
};

/*
 * Acceptor nit. Parametar: pokazivac na AcceptorArgs. Radi dok se ne postavi g_shutdownEvent.
 * Pre pokretanja mora da se pozove Sessions_Init.
 * Povratna vrednost: 0, ili 1 ako nit nije mogla da pocne sa radom.
 */
DWORD WINAPI AcceptorThread(LPVOID args);
