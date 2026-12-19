#pragma once
/*
 * Sender.h
 * Notification Sender nit (poglavlje 2.7): jedina nit koja salje poruke klijentima.
 * Poruke uzima iz OutboxQueue redova, a sendAll poziva van svih brava.
 */

#include "Network.h"

/*
 * Nit za slanje. Ceka na outboxEvent i salje dok u redovima ima poruka.
 * Ako slanje ne uspe ili istekne SO_SNDTIMEO, prekida vezu samo sa tim klijentom.
 * Na g_shutdownEvent zavrsava slanje koje je u toku, a neposlate poruke ostaju u redovima
 * i brise ih Sessions_Destroy. Pre pokretanja mora da se pozove Sessions_Init.
 */
DWORD WINAPI SenderThread(LPVOID unused);
