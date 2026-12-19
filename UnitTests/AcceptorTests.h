#pragma once
/*
 * AcceptorTests.h
 * Testovi select petlje preko loopback-a: deljenje TCP toka na poruke, neispravno zaglavlje,
 * prekid veze, puna tabela, vise klijenata odjednom i zavrsetak niti pri gasenju.
 */

/* Pokrece sve testove Acceptor niti; rezultati idu u brojace iz TestFramework.h. */
void runAcceptorTests();
