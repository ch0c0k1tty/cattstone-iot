#include "mitty_message.h"

#include <string.h>

void mitty_put_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

void mitty_put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

uint16_t mitty_get_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

uint32_t mitty_get_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

mitty_status_t mitty_encode(const mitty_message_t *msg, mitty_tag_fn tag, void *tag_ctx, uint8_t *out, size_t *out_len) {
    if (!msg || !tag || !out || !out_len) return MITTY_ERR_ARGS;
    if (msg->length > MITTY_MAX_PAYLOAD) return MITTY_ERR_SIZE;

    out[0] = msg->version;
    out[1] = msg->type;
    out[2] = msg->flags;
    out[3] = msg->length;
    mitty_put_u32(out + 4, msg->counter);
    mitty_put_u16(out + 8, msg->component);
    out[10] = msg->member;
    out[11] = msg->value_type;
    memcpy(out + MITTY_HEADER_SIZE, msg->payload, msg->length);

    const size_t body = MITTY_HEADER_SIZE + msg->length;
    if (!tag(tag_ctx, out, body, out + body)) return MITTY_ERR_ARGS;
    *out_len = body + MITTY_TAG_SIZE;
    return MITTY_OK;
}

// Compares without stopping at the first difference.
static bool same_tag(const uint8_t *a, const uint8_t *b) {
    uint8_t diff = 0;
    for (size_t i = 0; i < MITTY_TAG_SIZE; i++) diff |= (uint8_t)(a[i] ^ b[i]);
    return diff == 0;
}

mitty_status_t mitty_decode(const uint8_t *in, size_t in_len, mitty_tag_fn tag, void *tag_ctx, mitty_message_t *msg) {
    if (!in || !tag || !msg) return MITTY_ERR_ARGS;
    if (in_len < MITTY_HEADER_SIZE + MITTY_TAG_SIZE || in_len > MITTY_MAX_FRAME) return MITTY_ERR_SIZE;

    const uint8_t length = in[3];
    if (length > MITTY_MAX_PAYLOAD || in_len != (size_t)MITTY_HEADER_SIZE + length + MITTY_TAG_SIZE) return MITTY_ERR_SIZE;

    const size_t body = MITTY_HEADER_SIZE + length;
    uint8_t expected[MITTY_TAG_SIZE];
    if (!tag(tag_ctx, in, body, expected) || !same_tag(expected, in + body)) return MITTY_ERR_TAG;

    memset(msg, 0, sizeof(*msg));
    msg->version = in[0];
    msg->type = in[1];
    msg->flags = in[2];
    msg->length = length;
    msg->counter = mitty_get_u32(in + 4);
    msg->component = mitty_get_u16(in + 8);
    msg->member = in[10];
    msg->value_type = in[11];
    memcpy(msg->payload, in + MITTY_HEADER_SIZE, length);
    return msg->version == MITTY_VERSION ? MITTY_OK : MITTY_ERR_VERSION;
}

void mitty_replay_init(mitty_replay_t *r) {
    r->highest = 0;
    r->any = false;
}

mitty_replay_result_t mitty_replay_check(mitty_replay_t *r, uint32_t counter) {
    if (r->any && counter == r->highest) return MITTY_REPLAY_DUPLICATE;
    if (r->any && counter < r->highest) return MITTY_REPLAY_OLD;
    r->highest = counter;
    r->any = true;
    return MITTY_REPLAY_NEW;
}
