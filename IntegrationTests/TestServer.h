#pragma once
/*
 * TestServer.h
 * Pokretanje i gasenje pravog ExchangeServer.exe iz istog foldera u kome je i test.
 * Server cita komande iz pipe-a. Ako se test srusi, pipe se zatvara i server se sam gasi.
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

struct TestServer {
    HANDLE process;
    HANDLE input;          /* kraj pipe-a za slanje komandi serveru */
    unsigned short port;
};

/*
 * Pokrece server i ceka da pocne da prima konekcije.
 * Parametri: firstCloseS i intervalS su T_close_0 i deltaT u sekundama.
 * Povratna vrednost: false ako server nije pokrenut; tada nema sta da se oslobadja.
 */
bool TestServer_Start(TestServer* server, unsigned short port, int firstCloseS, int intervalS);

/*
 * Salje komandu exit i ceka kraj procesa.
 * Povratna vrednost: true ako se server sam zavrsio za 5 s sa kodom 0.
 */
bool TestServer_Stop(TestServer* server);
