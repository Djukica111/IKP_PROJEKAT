/*
 * IntegrationTests - funkcionalni i stress testovi preko mreze.
 * Pokrece ExchangeServer.exe iz istog foldera, pa pre testa mora da se napravi ceo projekat.
 *
 * Upotreba: IntegrationTests            funkcionalni testovi
 *           IntegrationTests stress     Stress test 1 i 2
 *           IntegrationTests stress <trgovaca> <ponuda> <trajanje_s> <T_close_0_s> <deltaT_s>
 */
#include "Network.h"
#include "Scenarios.h"
#include "StressTests.h"
#include "../UnitTests/TestFramework.h"
#include <stdlib.h>
#include <string.h>

int g_testChecks = 0;
int g_testFailures = 0;

/* Cita ceo broj. Vraca false ako zapis nije ispravan ili je van opsega minimum..maximum. */
static bool parseNumber(const char* text, int minimum, int maximum, int* value) {
    char* end = 0;
    const long number = strtol(text, &end, 10);
    *value = static_cast<int>(number);
    return end != text && *end == '\0' && number >= minimum && number <= maximum;
}

static void runFunctionalTests() {
    runConnectionTests();
    runTradingScenarios();
    runCloseScenario();
    runDisconnectScenario();
    runLoadGeneratorTests();
}

int main(int argc, char** argv) {
    const bool stress = argc > 1 && strcmp(argv[1], "stress") == 0;
    StressConfig custom = {};
    const bool valid = argc == 1 || (stress && argc == 2) || (stress && argc == 7 &&
        parseNumber(argv[2], 1, 100, &custom.traders) &&
        parseNumber(argv[3], custom.traders, 1000000, &custom.offers) &&
        parseNumber(argv[4], 0, 3600, &custom.durationS) &&
        parseNumber(argv[5], 1, 3600, &custom.firstCloseS) &&
        parseNumber(argv[6], 1, 3600, &custom.intervalS));
    if (!valid) {
        printf("Upotreba: IntegrationTests\n"
               "          IntegrationTests stress [<trgovaca 1-100> <ponuda> <trajanje_s> <T_close_0_s> <deltaT_s>]\n");
        return 1;
    }
    if (!initWinsock()) return 1;
    if (!stress) runFunctionalTests();
    else if (argc == 7) runStressTest("Stress test sa zadatim parametrima", &custom);
    else {
        runStressTest("Stress test 1: malo opterecenje", &STRESS_TEST_1);
        runStressTest("Stress test 2: veliko opterecenje", &STRESS_TEST_2);
    }
    cleanupWinsock();
    printf("\nIntegration tests passed: %d, failed: %d\n", g_testChecks - g_testFailures, g_testFailures);
    return testFailures() == 0 ? 0 : 1;
}
