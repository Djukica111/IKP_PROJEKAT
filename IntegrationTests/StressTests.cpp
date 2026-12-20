#include "StressTests.h"
#include "TestServer.h"
#include "../TraderClient/LoadGenerator.h"
#include "../UnitTests/TestFramework.h"

const StressConfig STRESS_TEST_1 = { 10, 500, 5, 7, 1 };
const StressConfig STRESS_TEST_2 = { 50, 10000, 10, 2, 2 };

static const unsigned short STRESS_PORT = 27997;
static const int CANCEL_PERCENT = 10;
static const unsigned int QUIET_MS = 500; /* toliko bez poruka znaci da je sve stiglo */
static const unsigned int EXTRA_WAIT_MS = 10000;

static void checkResult(const StressConfig* config, const LoadConfig* load, const LoadResult* result) {
    TEST_CHECK(Load_Succeeded(load, result));
    /* Svaki zahtev je prihvacen ili odbijen iz ocekivanog razloga. */
    TEST_CHECK(result->accepted + result->cancelled + result->errors[ERR_MARKET_CLOSED] +
               result->errors[ERR_OFFER_NOT_FOUND] == result->offersSent + result->cancelsSent);
    if (config->durationS < config->firstCloseS) TEST_CHECK(result->accepted == config->offers);
    /* Povlacenja su oko 10% svih zahteva. */
    const int requests = result->offersSent + result->cancelsSent;
    TEST_CHECK(result->cancelsSent * 100 >= requests * (CANCEL_PERCENT - 1));
    TEST_CHECK(result->cancelsSent * 100 <= requests * (CANCEL_PERCENT + 1));
    /* Obe strane svake transakcije su obavestene. */
    TEST_CHECK(result->trades > 0 && result->trades % 2 == 0);
}

static void runLoad(const StressConfig* config, Evaluator* evaluator) {
    const LoadConfig loadConfig = { "127.0.0.1", STRESS_PORT, config->traders, config->offers, CANCEL_PERCENT,
        static_cast<unsigned int>(config->durationS) * 1000, 1, evaluator };
    LoadGenerator load;
    LoadResult result;
    const bool connected = Load_Start(&load, &loadConfig);
    TEST_CHECK(connected);
    if (!connected) return;
    Load_Send(&load);

    const unsigned int closingMs = static_cast<unsigned int>(config->firstCloseS +
        config->intervalS * (PROTOCOL_HOURS_PER_DAY - 1)) * 1000;
    TEST_CHECK(Load_WaitAllHours(&load, closingMs + EXTRA_WAIT_MS));
    TEST_CHECK(Load_WaitQuiet(&load, QUIET_MS, EXTRA_WAIT_MS)); /* TRADE_EXEC moze da stigne posle HOUR_RESULT */
    Load_Finish(&load, &result);
    Load_Print(&result);
    checkResult(config, &loadConfig, &result);
    TEST_CHECK(Evaluator_PrintReport(evaluator) == 0);
}

void runStressTest(const char* name, const StressConfig* config) {
    TEST_SECTION(name);
    printf("%d trgovaca, %d ponuda za %d s, T_close_0 = %d s, deltaT = %d s\n", config->traders, config->offers,
           config->durationS, config->firstCloseS, config->intervalS);
    TestServer server;
    const bool started = TestServer_Start(&server, STRESS_PORT, config->firstCloseS, config->intervalS);
    TEST_CHECK(started);
    if (!started) return;
    Evaluator evaluator;
    Evaluator_Init(&evaluator);
    runLoad(config, &evaluator);
    Evaluator_Destroy(&evaluator);
    TEST_CHECK(TestServer_Stop(&server));
}
