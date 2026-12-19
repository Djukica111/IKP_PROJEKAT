#pragma once
/*
 * ClientCommand.h
 * Tumacenje komandi trgovca. Cena se unosi u EUR/MWh, a kolicina u MWh; pretvaraju se u cente i
 * kWh celobrojno, bez float/double, pa nema greske zaokruzivanja.
 */

#include <stdint.h>

enum ClientCommandType {
    CLIENT_INVALID = 0,
    CLIENT_SUBMIT,   /* buy|sell <sat> <cena> <kolicina> */
    CLIENT_CANCEL,   /* cancel <sat> <offer_id> */
    CLIENT_HELP,
    CLIENT_EXIT
};

struct ClientCommand {
    ClientCommandType type;
    uint8_t side;          /* SUBMIT: WireSide */
    uint8_t hour;          /* SUBMIT i CANCEL */
    uint64_t priceCents;   /* SUBMIT */
    uint64_t qtyKwh;       /* SUBMIT */
    uint64_t offerId;      /* CANCEL */
    const char* error;     /* INVALID: objasnjenje za korisnika, inace 0 */
};

/* Uputstvo za komande. */
extern const char* const CLIENT_COMMAND_HELP;

/*
 * Tumaci jednu liniju. Velika i mala slova su ista, a decimalni znak je tacka ili zarez.
 * Rezultat se upisuje u command; neispravna linija daje CLIENT_INVALID i popunjen error.
 */
void ClientCommand_Parse(const char* line, ClientCommand* command);
