/*
 * UnitTests - zajednicki ulaz za jedinicne testove.
 * Svaki modul ima svoju funkciju run...Tests() u posebnom fajlu;
 * ovde se samo pozivaju i ispisuje zbirni rezultat.
 */
#include <stdio.h>
#include "TestFramework.h"
#include "NetworkTests.h"

int g_testChecks = 0;
int g_testFailures = 0;

int main() {
    runNetworkTests();
    /* Ovde se dodaju testovi struktura podataka (npr. runRingBufferTests();). */

    printf("\nUkupno provera: %d, neuspesnih: %d\n", g_testChecks, g_testFailures);
    printf(g_testFailures == 0 ? "SVI TESTOVI PROSLI\n" : "IMA NEUSPESNIH TESTOVA\n");
    return g_testFailures == 0 ? 0 : 1;
}
