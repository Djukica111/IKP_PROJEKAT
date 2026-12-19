#include "CommandReader.h"
#include <conio.h>
#include <string.h>

enum ReadStatus { READ_NOTHING, READ_CHAR, READ_END };

static ReadStatus readConsoleChar(char* c) {
    if (!_kbhit()) return READ_NOTHING;
    const int key = _getch();
    if (key == 0 || key == 0xE0) { /* strelice i funkcijski tasteri salju dva koda */
        _getch();
        *c = '\0';
        return READ_CHAR;
    }
    *c = static_cast<char>(key);
    return READ_CHAR;
}

static ReadStatus readStreamChar(HANDLE input, char* c) {
    DWORD available = 0;
    if (GetFileType(input) == FILE_TYPE_PIPE) {
        if (!PeekNamedPipe(input, 0, 0, 0, &available, 0)) return READ_END;
        if (available == 0) return READ_NOTHING;
    }
    DWORD read = 0;
    return ReadFile(input, c, 1, &read, 0) && read == 1 ? READ_CHAR : READ_END;
}

/* _getch ne ispisuje znakove, pa se unos na konzoli prikazuje ovde. */
static void echo(const CommandReader* reader, const char* text) {
    if (reader->isConsole) _cputs(text);
}

void CommandReader_Init(CommandReader* reader, HANDLE input) {
    DWORD mode = 0;
    reader->input = input;
    reader->isConsole = GetConsoleMode(input, &mode) != 0;
    reader->length = 0;
}

CommandStatus CommandReader_Poll(CommandReader* reader, char* command) {
    while (true) {
        char c = '\0';
        const ReadStatus status = reader->isConsole ? readConsoleChar(&c) : readStreamChar(reader->input, &c);
        if (status == READ_NOTHING) return COMMAND_NONE;
        if (status == READ_END && reader->length == 0) return COMMAND_END;

        if (status == READ_END || c == '\n' || c == '\r') {
            if (reader->length == 0) continue; /* prazna linija ili drugi znak para \r\n */
            echo(reader, "\r\n");
            memcpy(command, reader->line, reader->length);
            command[reader->length] = '\0';
            reader->length = 0;
            return COMMAND_READY;
        }
        if (c == '\b') {
            if (reader->length > 0) {
                --reader->length;
                echo(reader, "\b \b");
            }
        }
        else if (static_cast<unsigned char>(c) >= ' ' && reader->length < COMMAND_MAX_LENGTH - 1) {
            reader->line[reader->length++] = c;
            const char text[2] = { c, '\0' };
            echo(reader, text);
        }
    }
}
