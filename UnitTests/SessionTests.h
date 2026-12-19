#pragma once
/*
 * SessionTests.h
 * Testovi tabele sesija preko loopback konekcija:
 * prijava, prekid veze, prekid tokom slanja i puna tabela.
 */

/* Pokrece sve testove sesija; rezultati idu u brojace iz TestFramework.h. Inicijalizuje WinSock. */
void runSessionTests();
