#pragma once
/*
 * Scenarios.h
 * Funkcionalni testovi preko mreze: pravi server i prave klijentske veze (poglavlje 5.2).
 */

/* Pokretanje servera, prijava trgovaca i gasenje servera dok su klijenti povezani. */
void runConnectionTests();

/* Scenariji 1-4: uparivanje, delimicno ispunjenje, vise transakcija, povlacenje i autorizacija. */
void runTradingScenarios();

/* Scenario 5: zatvaranje sata, statistika, istek i zakasneli zahtevi, sa deltaT = 3 s. */
void runCloseScenario();

/* Nagli prekid veze: ponude ostaju u knjizi, a trgovac moze ponovo da se prijavi. */
void runDisconnectScenario();

/* Generator opterecenja: odgovor na svaki zahtev, udeo povlacenja, trajanje i prekid servera. */
void runLoadGeneratorTests();
