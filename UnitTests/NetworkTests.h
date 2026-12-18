#pragma once
/*
 * NetworkTests.h
 * Testovi zajednicke mrezne biblioteke (CommonNetwork): serijalizacija svih poruka
 * protokola, okvirovanje (parseFrame / buildMessage) i slanje/prijem preko loopback soketa.
 */

/*
 * Pokrece sve testove mrezne biblioteke.
 * Rezultati se upisuju u globalne brojace iz TestFramework.h.
 */
void runNetworkTests();
