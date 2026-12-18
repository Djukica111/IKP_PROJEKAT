#pragma once
/*
 * TestFramework.h
 * Minimalni okvir za jedinicne testove (bez STL-a i spoljnih biblioteka).
 *
 * Upotreba:
 *   TEST_CHECK(uslov);              - beleze se uspesne/neuspesne provere
 *   TEST_SECTION("naziv");          - ispisuje naslov grupe testova
 *   testFailures()                  - broj neuspesnih provera (za povratnu vrednost main-a)
 */

#include <stdio.h>

/* Brojaci provera; definisani u main.cpp. */
extern int g_testChecks;
extern int g_testFailures;

/* Proverava uslov; pri neuspehu ispisuje fajl, liniju i izraz. */
#define TEST_CHECK(cond)                                                        \
    do {                                                                        \
        g_testChecks++;                                                         \
        if (!(cond)) {                                                          \
            g_testFailures++;                                                   \
            printf("  [FAIL] %s:%d  %s\n", __FILE__, __LINE__, #cond);          \
        }                                                                       \
    } while (0)

/* Ispisuje naslov grupe testova. */
#define TEST_SECTION(name) printf("== %s\n", name)

/* Vraca ukupan broj neuspesnih provera do sada. */
inline int testFailures() { return g_testFailures; }
