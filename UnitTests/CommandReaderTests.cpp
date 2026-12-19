#include "CommandReaderTests.h"
#include "TestFramework.h"
#include "../ExchangeServer/CommandReader.h"
#include <string.h>

static void writeText(HANDLE pipe, const char* text) {
    DWORD written = 0;
    TEST_CHECK(WriteFile(pipe, text, static_cast<DWORD>(strlen(text)), &written, 0) && written == strlen(text));
}

void runCommandReaderTests() {
    TEST_SECTION("Komande: citanje bez blokiranja");
    HANDLE readEnd = 0, writeEnd = 0;
    CommandReader reader;
    char command[COMMAND_MAX_LENGTH];
    TEST_CHECK(CreatePipe(&readEnd, &writeEnd, 0, 0));
    CommandReader_Init(&reader, readEnd);

    TEST_CHECK(CommandReader_Poll(&reader, command) == COMMAND_NONE); /* prazan ulaz ne blokira */
    writeText(writeEnd, "ex");
    TEST_CHECK(CommandReader_Poll(&reader, command) == COMMAND_NONE); /* pola komande */
    writeText(writeEnd, "it\r\n\r\nstatx\b\n");
    TEST_CHECK(CommandReader_Poll(&reader, command) == COMMAND_READY && strcmp(command, "exit") == 0);
    TEST_CHECK(CommandReader_Poll(&reader, command) == COMMAND_READY && strcmp(command, "stat") == 0);
    TEST_CHECK(CommandReader_Poll(&reader, command) == COMMAND_NONE);

    for (int i = 0; i < 100; ++i) writeText(writeEnd, "a"); /* predugacka linija se skracuje */
    writeText(writeEnd, "\nexit");
    TEST_CHECK(CommandReader_Poll(&reader, command) == COMMAND_READY && strlen(command) == COMMAND_MAX_LENGTH - 1);
    CloseHandle(writeEnd);
    TEST_CHECK(CommandReader_Poll(&reader, command) == COMMAND_READY && strcmp(command, "exit") == 0);
    TEST_CHECK(CommandReader_Poll(&reader, command) == COMMAND_END);
    CloseHandle(readEnd);
}
