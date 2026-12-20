#pragma once
/*
 * Network.h
 * Zajednicka mrezna biblioteka (WinSock2): inicijalizacija, pouzdano slanje/prijem
 * tacnog broja bajtova i pomocne funkcije za kreiranje i podesavanje soketa.
 * Koriste je i ExchangeServer i TraderClient.
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

/* Keep-alive za veze klijenta i servera: nestala druga strana se primeti za oko 15 s. */
#define KEEP_ALIVE_IDLE_MS 5000
#define KEEP_ALIVE_INTERVAL_MS 1000

/* Rezultat operacija sendAll / recvAll. */
enum NetResult {
    NET_OK      = 0,  /* svi bajtovi su preneti */
    NET_CLOSED  = 1,  /* druga strana je uredno zatvorila vezu (recv vratio 0) */
    NET_TIMEOUT = 2,  /* isteklo vreme cekanja (WSAETIMEDOUT, npr. zbog SO_SNDTIMEO) */
    NET_ERROR   = 3,  /* ostale greske soketa */
    NET_BAD_MESSAGE = 4 /* primljena poruka krsi protokol (nepoznat tip / pogresna duzina) */
};

/*
 * Inicijalizuje WinSock 2.2. Poziva se jednom na pocetku programa.
 * Povratna vrednost: true ako je WSAStartup uspeo.
 */
bool initWinsock();

/*
 * Oslobadja WinSock (WSACleanup). Poziva se jednom na kraju programa.
 */
void cleanupWinsock();

/*
 * Salje tacno `len` bajtova iz bafera `buf`, ponavljajuci send() dok se sve ne posalje.
 * Parametri: sock - povezan TCP soket; buf - podaci; len - broj bajtova.
 * Povratna vrednost: NET_OK, NET_TIMEOUT (istekao SO_SNDTIMEO) ili NET_ERROR.
 */
NetResult sendAll(SOCKET sock, const char* buf, int len);

/*
 * Prima tacno `len` bajtova u bafer `buf`, ponavljajuci recv() dok se sve ne primi.
 * Parametri: sock - povezan TCP soket; buf - odredisni bafer (najmanje len B); len - broj bajtova.
 * Povratna vrednost: NET_OK, NET_CLOSED (veza zatvorena), NET_TIMEOUT ili NET_ERROR.
 */
NetResult recvAll(SOCKET sock, char* buf, int len);

/*
 * Kreira TCP soket koji slusa na svim interfejsima na datom portu (SO_REUSEADDR iskljucen,
 * SO_EXCLUSIVEADDRUSE ukljucen).
 * Parametri: port - TCP port; backlog - duzina reda konekcija za listen().
 * Povratna vrednost: soket u stanju listen ili INVALID_SOCKET pri gresci.
 */
SOCKET createListenSocket(unsigned short port, int backlog);

/*
 * Uspostavlja TCP konekciju ka serveru.
 * Parametri: ip - IPv4 adresa servera u tekstualnom obliku (npr. "127.0.0.1"); port - TCP port.
 * Povratna vrednost: povezan soket ili INVALID_SOCKET pri gresci.
 */
SOCKET connectToServer(const char* ip, unsigned short port);

/*
 * Postavlja vremensko ogranicenje za send() (SO_SNDTIMEO). Stiti server od sporog klijenta.
 * Parametri: sock - soket; timeoutMs - vreme u milisekundama.
 * Povratna vrednost: true ako je opcija uspesno postavljena.
 */
bool setSendTimeout(SOCKET sock, DWORD timeoutMs);

/*
 * Postavlja vremensko ogranicenje za recv() (SO_RCVTIMEO).
 * Parametri: sock - soket; timeoutMs - vreme u milisekundama.
 * Povratna vrednost: true ako je opcija uspesno postavljena.
 */
bool setRecvTimeout(SOCKET sock, DWORD timeoutMs);

/*
 * Iskljucuje Nagle algoritam (TCP_NODELAY) radi manje latencije malih poruka.
 * Parametar: sock - soket. Povratna vrednost: true ako je opcija postavljena.
 */
bool setNoDelay(SOCKET sock);

/*
 * Ukljucuje TCP keep-alive: posle idleMs bez saobracaja proverava se da li druga strana postoji.
 * Bez toga se nestanak mreze ili struje kod druge strane ne primecuje dok joj se nesto ne posalje.
 * Parametri: sock - soket; idleMs - trajanje mirovanja pre provere; intervalMs - razmak provera.
 * Windows prekida vezu posle 10 neuspelih provera, pa recv tada vraca gresku.
 * Povratna vrednost: true ako je opcija postavljena.
 */
bool setKeepAlive(SOCKET sock, DWORD idleMs, DWORD intervalMs);

/*
 * Bezbedno zatvara soket: shutdown(SD_BOTH) pa closesocket, i postavlja ga na INVALID_SOCKET.
 * Parametar: sock - pokazivac na soket; ako je vec INVALID_SOCKET, ne radi nista.
 */
void closeSocketSafe(SOCKET* sock);
