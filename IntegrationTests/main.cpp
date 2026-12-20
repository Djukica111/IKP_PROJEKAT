/*
 * IntegrationTests - funkcionalni testovi preko mreze.
 * Pokrece ExchangeServer.exe iz istog foldera, pa pre testa mora da se napravi ceo projekat.
 */
#include "Network.h"
#include "Scenarios.h"
#include "../UnitTests/TestFramework.h"

int g_testChecks = 0;
int g_testFailures = 0;

int main() {
    if (!initWinsock()) return 1;
    runConnectionTests();
    runTradingScenarios();
    runCloseScenario();
    runDisconnectScenario();
    runLoadGeneratorTests();
    cleanupWinsock();
    printf("\nIntegration tests passed: %d, failed: %d\n", g_testChecks - g_testFailures, g_testFailures);
    return testFailures() == 0 ? 0 : 1;
}
