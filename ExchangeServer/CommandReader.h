#pragma once
/*
 * CommandReader.h
 * Citanje komandi sa standardnog ulaza bez blokiranja. Glavna nit tako istovremeno prati i
 * g_shutdownEvent (Ctrl+C), pa nijedna nit ne ostaje zaglavljena u citanju pri gasenju.
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

/* Najduza komanda, ukljucujuci '\0'. Visak znakova se odbacuje. */
#define COMMAND_MAX_LENGTH 64

enum CommandStatus {
    COMMAND_NONE = 0,  /* jos nema cele linije */
    COMMAND_READY,     /* procitana je cela linija */
    COMMAND_END        /* ulaz je zatvoren, komandi vise nece biti */
};

struct CommandReader {
    HANDLE input;
    bool isConsole;
    char line[COMMAND_MAX_LENGTH];
    int length;
};

/* Priprema citanje iz datog ulaza (konzola, pipe ili fajl). Ne preuzima vlasnistvo nad njim. */
void CommandReader_Init(CommandReader* reader, HANDLE input);

/*
 * Cita znakove koji su vec stigli i odmah se vraca.
 * Parametar command (COMMAND_MAX_LENGTH B) dobija liniju bez znaka za novi red kada je COMMAND_READY.
 */
CommandStatus CommandReader_Poll(CommandReader* reader, char* command);
