#pragma once
/*
 * Serialization.h
 * Eksplicitna serijalizacija/deserijalizacija poruka protokola u mrezni redosled
 * bajtova (big-endian). Polja se upisuju jedno po jedno, pa raspored u memoriji
 * (struct padding) nema uticaja na format na mrezi.
 *
 * Konvencija:
 *  - serializeX(msg, out) upisuje telo poruke u `out` (najmanje BODY_SIZE_X bajtova)
 *    i vraca broj upisanih bajtova.
 *  - deserializeX(in, len, msg) cita telo iz `in` duzine `len`; vraca false ako
 *    len nije tacno BODY_SIZE_X.
 */

#include <stdint.h>
#include "Protocol.h"

/* ---------------- Konverzija redosleda bajtova ---------------- */

/* Pretvara 64-bitnu vrednost iz redosleda domacina u mrezni (big-endian). */
uint64_t hostToNet64(uint64_t value);

/* Pretvara 64-bitnu vrednost iz mreznog (big-endian) u redosled domacina. */
uint64_t netToHost64(uint64_t value);

/* ---------------- Primitivni upis / citanje ----------------
 * buf - bafer; pos - trenutna pozicija koja se pomera za velicinu polja.
 * Funkcije ne proveravaju granice: pozivalac garantuje dovoljno mesta. */

void writeU8(uint8_t* buf, int* pos, uint8_t value);
void writeU16(uint8_t* buf, int* pos, uint16_t value);
void writeU32(uint8_t* buf, int* pos, uint32_t value);
void writeU64(uint8_t* buf, int* pos, uint64_t value);

uint8_t  readU8(const uint8_t* buf, int* pos);
uint16_t readU16(const uint8_t* buf, int* pos);
uint32_t readU32(const uint8_t* buf, int* pos);
uint64_t readU64(const uint8_t* buf, int* pos);

/* ---------------- Zaglavlje ---------------- */

/*
 * Upisuje zaglavlje u `out` (PROTOCOL_HEADER_SIZE bajtova).
 * Povratna vrednost: PROTOCOL_HEADER_SIZE.
 */
int serializeHeader(const MsgHeader* header, uint8_t* out);

/*
 * Cita zaglavlje iz `in` (PROTOCOL_HEADER_SIZE bajtova) u `header`.
 * Ne proverava ispravnost tipa ni duzine - to radi validateHeader.
 */
void deserializeHeader(const uint8_t* in, MsgHeader* header);

/*
 * Proverava da li je tip poruke poznat i da li payload_length odgovara tom tipu.
 * Povratna vrednost: true ako je zaglavlje ispravno.
 */
bool validateHeader(const MsgHeader* header);

/* ---------------- Tela poruka ---------------- */

int  serializeLogin(const LoginMsg* msg, uint8_t* out);
bool deserializeLogin(const uint8_t* in, int len, LoginMsg* msg);

int  serializeSubmitOffer(const SubmitOfferMsg* msg, uint8_t* out);
bool deserializeSubmitOffer(const uint8_t* in, int len, SubmitOfferMsg* msg);

int  serializeCancelOffer(const CancelOfferMsg* msg, uint8_t* out);
bool deserializeCancelOffer(const uint8_t* in, int len, CancelOfferMsg* msg);

int  serializeOfferAck(const OfferAckMsg* msg, uint8_t* out);
bool deserializeOfferAck(const uint8_t* in, int len, OfferAckMsg* msg);

int  serializeTradeExec(const TradeExecMsg* msg, uint8_t* out);
bool deserializeTradeExec(const uint8_t* in, int len, TradeExecMsg* msg);

int  serializeHourResult(const HourResultMsg* msg, uint8_t* out);
bool deserializeHourResult(const uint8_t* in, int len, HourResultMsg* msg);

int  serializeOfferExpired(const OfferExpiredMsg* msg, uint8_t* out);
bool deserializeOfferExpired(const uint8_t* in, int len, OfferExpiredMsg* msg);

int  serializeError(const ErrorMsg* msg, uint8_t* out);
bool deserializeError(const uint8_t* in, int len, ErrorMsg* msg);
