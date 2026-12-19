#pragma once
/*
 * SenderTests.h
 * Testovi Notification Sender niti preko loopback-a, zajedno sa Acceptor niti.
 * Pokrivaju i sporog klijenta, nagli prekid veze i uredno gasenje svih niti servera.
 */

/* Pokrece sve testove slanja; rezultati idu u brojace iz TestFramework.h. */
void runSenderTests();
