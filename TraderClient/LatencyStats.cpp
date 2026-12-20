#include "LatencyStats.h"
#include "Serialization.h"
#include <stdio.h>
#include <stdlib.h>

void Latency_Add(LatencyStats* stats, uint64_t latencyUs) {
    if (!stats->samples.append(latencyUs)) stats->memoryError = true;
}

/* Vreme ne moze da bude negativno; buduca oznaka bi znacila da nije sa ovog racunara. */
static void addSince(LatencyStats* stats, uint64_t sentUs, uint64_t nowUs) {
    if (sentUs != 0 && sentUs <= nowUs) Latency_Add(stats, nowUs - sentUs);
}

void Latency_OnMessage(LatencyStats* ackStats, LatencyStats* tradeStats, const MsgHeader* header,
                       const uint8_t* body, uint64_t nowUs) {
    const int length = static_cast<int>(header->payload_length);
    if (header->msg_type == MSG_OFFER_ACK) {
        OfferAckMsg m;
        if (deserializeOfferAck(body, length, &m) && m.status == OFFER_STATUS_ACTIVE) {
            addSince(ackStats, m.client_ts_us, nowUs);
        }
    }
    else if (header->msg_type == MSG_TRADE_EXEC && (header->flags & PROTOCOL_FLAG_IS_TAKER)) {
        TradeExecMsg m;
        if (deserializeTradeExec(body, length, &m)) addSince(tradeStats, m.client_ts_us, nowUs);
    }
}

void Latency_Merge(LatencyStats* target, const LatencyStats* source) {
    if (source->memoryError) target->memoryError = true;
    for (size_t i = 0; i < source->samples.size(); ++i) Latency_Add(target, source->samples[i]);
}

static int compareSamples(const void* left, const void* right) {
    const uint64_t a = *static_cast<const uint64_t*>(left);
    const uint64_t b = *static_cast<const uint64_t*>(right);
    return a < b ? -1 : a > b;
}

LatencySummary Latency_Summarize(LatencyStats* stats) {
    LatencySummary summary = {};
    const size_t count = stats->samples.size();
    if (count == 0) return summary;

    uint64_t* samples = stats->samples.data();
    qsort(samples, count, sizeof(uint64_t), compareSamples);
    uint64_t sum = 0;
    for (size_t i = 0; i < count; ++i) sum += samples[i];
    summary.count = count;
    summary.minUs = samples[0];
    summary.averageUs = (sum + count / 2) / count;
    summary.p95Us = samples[(count * 95 + 99) / 100 - 1]; /* rang = zaokruzeno navise 0,95 * n */
    summary.maxUs = samples[count - 1];
    return summary;
}

void Latency_Print(const char* name, const LatencySummary* summary) {
    if (summary->count == 0) {
        printf("%-24s nema uzoraka\n", name);
        return;
    }
    printf("%-24s uzoraka %6zu | min %llu.%03llu | prosek %llu.%03llu | P95 %llu.%03llu | max %llu.%03llu ms\n",
           name, summary->count, summary->minUs / 1000, summary->minUs % 1000,
           summary->averageUs / 1000, summary->averageUs % 1000, summary->p95Us / 1000, summary->p95Us % 1000,
           summary->maxUs / 1000, summary->maxUs % 1000);
}
