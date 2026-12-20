#pragma once
/*
 * Scenarios.h
 * Funkcionalni testovi preko mreze: pravi server i prave klijentske veze (poglavlje 5.2).
 */

/* Pokretanje servera, prijava trgovaca i gasenje servera dok su klijenti povezani. */
void runConnectionTests();

/* Scenariji 1-4: uparivanje, delimicno ispunjenje, vise transakcija, povlacenje i autorizacija. */
void runTradingScenarios();
