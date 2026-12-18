#include "MessageIO.h"
#include "Serialization.h"

int buildMessage(uint8_t msgType, uint8_t flags, const uint8_t* body, uint32_t bodyLen, uint8_t* out) {
    MsgHeader header;
    header.payload_length = bodyLen;
    header.msg_type = msgType;
    header.flags = flags;
    int pos = serializeHeader(&header, out);
    for (uint32_t i = 0; i < bodyLen; i++) {
        out[pos++] = body[i];
    }
    return pos;
}

NetResult sendMessage(SOCKET sock, uint8_t msgType, uint8_t flags, const uint8_t* body, uint32_t bodyLen) {
    if (bodyLen > PROTOCOL_MAX_BODY_SIZE) {
        return NET_BAD_MESSAGE;
    }
    uint8_t frame[PROTOCOL_MAX_FRAME_SIZE];
    int frameLen = buildMessage(msgType, flags, body, bodyLen, frame);
    return sendAll(sock, (const char*)frame, frameLen);
}

NetResult recvMessage(SOCKET sock, MsgHeader* header, uint8_t* body) {
    uint8_t raw[PROTOCOL_HEADER_SIZE];
    NetResult r = recvAll(sock, (char*)raw, PROTOCOL_HEADER_SIZE);
    if (r != NET_OK) {
        return r;
    }
    deserializeHeader(raw, header);
    if (!validateHeader(header)) {
        return NET_BAD_MESSAGE;
    }
    return recvAll(sock, (char*)body, (int)header->payload_length);
}

FrameStatus parseFrame(const uint8_t* buf, int len, MsgHeader* header, int* frameLen) {
    if (len < PROTOCOL_HEADER_SIZE) {
        return FRAME_INCOMPLETE;
    }
    deserializeHeader(buf, header);
    if (!validateHeader(header)) {
        return FRAME_INVALID;
    }
    int total = PROTOCOL_HEADER_SIZE + (int)header->payload_length;
    if (len < total) {
        return FRAME_INCOMPLETE;
    }
    *frameLen = total;
    return FRAME_OK;
}
