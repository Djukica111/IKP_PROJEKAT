#pragma once
/*
 * SessionTests.h
 * Testovi tabele sesija i pravih Notify_* funkcija preko loopback konekcija:
 * prijava, slanje jednom trgovcu i svima, prekid veze i konkurentno punjenje redova.
 */

/* Pokrece sve testove sesija; rezultati idu u brojace iz TestFramework.h. Inicijalizuje WinSock. */
void runSessionTests();
