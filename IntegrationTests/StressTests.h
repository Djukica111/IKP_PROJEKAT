#pragma once
/*
 * StressTests.h
 * Stress testovi sa pravim serverom, merenjem latencije i proverom bilansa (poglavlje 5.3).
 */

struct StressConfig {
    int traders;
    int offers;        /* ukupno; jos oko 10% zahteva su povlacenja */
    int durationS;     /* na koliko se rasporedjuje slanje; 0 = sto brze */
    int firstCloseS;   /* T_close_0 */
    int intervalS;     /* deltaT */
};

/* Stress test 1: 10 trgovaca, 500 ponuda za 5 s; sati se zatvaraju tek posle slanja. */
extern const StressConfig STRESS_TEST_1;

/* Stress test 2: 50 trgovaca, 10.000 ponuda, deltaT = 2 s; sati se zatvaraju i tokom slanja. */
extern const StressConfig STRESS_TEST_2;

/*
 * Pokrece server i opterecenje, ceka zatvaranje sva 24 sata i ispisuje rezultate.
 * Proverava odgovor na svaki zahtev i bilans svakog sata: BUY = SELL = HOUR_RESULT.
 */
void runStressTest(const char* name, const StressConfig* config);
