#pragma once
/*
 * ServerGlobals.h
 * Globalno stanje servera koje dele sve niti. Definicije su u main.cpp (Vukasin).
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

/* 1 dok server radi; na gasenje se postavlja na 0 (InterlockedExchange). */
extern volatile LONG g_isRunning;

/* Manual-reset dogadjaj koji se postavlja pri gasenju; niti cekaju na njega umesto Sleep-a. */
extern HANDLE g_shutdownEvent;
