#include "ClientCommand.h"
#include "Domain.h"
#include "Protocol.h"
#include <string.h>

const char* const CLIENT_COMMAND_HELP =
    "Komande:\n"
    "  buy <sat> <cena EUR/MWh> <kolicina MWh>    ponuda za kupovinu, npr. buy 13 50.25 10\n"
    "  sell <sat> <cena EUR/MWh> <kolicina MWh>   ponuda za prodaju\n"
    "  cancel <sat> <offer_id>                    povlacenje ponude\n"
    "  help                                       ovo uputstvo\n"
    "  exit                                       izlaz\n";

static const int MAX_WORDS = 4;

/*
 * Pretvara decimalan broj u ceo broj pomnozen sa 10^decimals, npr. "50.25" sa 2 decimale u 5025.
 * Vraca false za neispravan zapis, previse decimala, nulu ili vrednost vecu od maximum.
 */
static bool parseScaled(const char* text, int decimals, uint64_t maximum, uint64_t* value) {
    uint64_t result = 0;
    int digits = 0;
    int fraction = -1; /* -1 = jos nema decimalnog znaka */
    for (; *text; ++text) {
        if (*text == '.' || *text == ',') {
            if (fraction >= 0 || digits == 0 || decimals == 0) return false;
            fraction = 0;
            continue;
        }
        if (*text < '0' || *text > '9') return false;
        const uint64_t digit = static_cast<uint64_t>(*text - '0');
        if (fraction >= 0 && ++fraction > decimals) return false;
        if (result > (maximum - digit) / 10) return false;
        result = result * 10 + digit;
        ++digits;
    }
    if (digits == 0 || fraction == 0) return false;
    for (int i = fraction < 0 ? 0 : fraction; i < decimals; ++i) {
        if (result > maximum / 10) return false;
        result *= 10;
    }
    *value = result;
    return result != 0;
}

/* Sat moze da bude 0, pa se tumaci odvojeno. */
static bool parseHour(const char* text, uint8_t* hour) {
    uint64_t value = 0;
    if (strcmp(text, "0") == 0) {
        *hour = 0;
        return true;
    }
    if (!parseScaled(text, 0, PROTOCOL_HOURS_PER_DAY - 1, &value)) return false;
    *hour = static_cast<uint8_t>(value);
    return true;
}

static void parseSubmit(char** words, uint8_t side, ClientCommand* command) {
    command->side = side;
    if (!parseHour(words[1], &command->hour)) command->error = "Sat mora da bude od 0 do 23.";
    else if (!parseScaled(words[2], 2, MAX_PRICE_CENTS, &command->priceCents))
        command->error = "Cena mora da bude od 0.01 do 10000 EUR/MWh, najvise 2 decimale.";
    else if (!parseScaled(words[3], 3, MAX_QUANTITY_KWH, &command->qtyKwh))
        command->error = "Kolicina mora da bude od 0.001 do 1000 MWh, najvise 3 decimale.";
    else command->type = CLIENT_SUBMIT;
}

static void parseCancel(char** words, ClientCommand* command) {
    if (!parseHour(words[1], &command->hour)) command->error = "Sat mora da bude od 0 do 23.";
    else if (!parseScaled(words[2], 0, UINT64_MAX, &command->offerId))
        command->error = "offer_id mora da bude pozitivan ceo broj.";
    else command->type = CLIENT_CANCEL;
}

void ClientCommand_Parse(const char* line, ClientCommand* command) {
    memset(command, 0, sizeof(*command));
    command->error = "Nepoznata komanda. Unesite help za uputstvo.";

    char copy[128];
    if (strlen(line) >= sizeof(copy)) return;
    strcpy_s(copy, line);
    char* words[MAX_WORDS];
    int count = 0;
    char* next = 0;
    for (char* word = strtok_s(copy, " \t", &next); word; word = strtok_s(0, " \t", &next)) {
        if (count == MAX_WORDS) return;
        words[count++] = word;
    }
    if (count == 0) return;

    if (_stricmp(words[0], "buy") == 0 && count == 4) {
        command->error = 0;
        parseSubmit(words, SIDE_BUY, command);
    }
    else if (_stricmp(words[0], "sell") == 0 && count == 4) {
        command->error = 0;
        parseSubmit(words, SIDE_SELL, command);
    }
    else if (_stricmp(words[0], "cancel") == 0 && count == 3) {
        command->error = 0;
        parseCancel(words, command);
    }
    else if (_stricmp(words[0], "help") == 0 && count == 1) {
        command->error = 0;
        command->type = CLIENT_HELP;
    }
    else if (_stricmp(words[0], "exit") == 0 && count == 1) {
        command->error = 0;
        command->type = CLIENT_EXIT;
    }
}
