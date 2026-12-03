#pragma once
// Frame encoder and decoder for shared/message_format.md. Pure C with no
// hardware dependencies, so it also builds on a computer (see
// buds/test/test_message.c).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MITTY_VERSION 1
#define MITTY_MAX_FRAME 64
#define MITTY_HEADER_SIZE 12
#define MITTY_TAG_SIZE 8
#define MITTY_MAX_PAYLOAD (MITTY_MAX_FRAME - MITTY_HEADER_SIZE - MITTY_TAG_SIZE)

typedef enum {
  MITTY_HELLO = 0x01,
  MITTY_DESCRIBE = 0x02,
  MITTY_READING = 0x10,
  MITTY_MOMENT = 0x11,
  MITTY_COMMAND = 0x20,
  MITTY_APPLIED = 0x21,
  MITTY_SYNC = 0x22,
  MITTY_ACK = 0x30,
  MITTY_REFUSE = 0x31,
  MITTY_FAULT = 0x40,
} mitty_type_t;

enum {
  MITTY_FLAG_ACK_REQUIRED = 1 << 0,
  MITTY_FLAG_RETRANSMIT = 1 << 1,
  MITTY_FLAG_FROM_HUB = 1 << 2,
};

typedef enum {
  MITTY_VALUE_UNKNOWN = 0,
  MITTY_VALUE_BOOL = 1,
  MITTY_VALUE_NAMED = 2,
  MITTY_VALUE_INT = 3,
  MITTY_VALUE_SCALED = 4,  // thousandths of the member's unit
} mitty_value_type_t;

typedef enum {
  MITTY_REFUSE_VERSION = 1,
  MITTY_REFUSE_UNKNOWN_MEMBER = 2,
  MITTY_REFUSE_BAD_VALUE = 3,
  MITTY_REFUSE_SAFEGUARD = 4,
  MITTY_REFUSE_SILENT = 5,
  MITTY_REFUSE_REPLAY = 6,
  MITTY_REFUSE_MALFORMED = 7,
} mitty_refuse_t;

typedef struct {
  uint8_t version;
  uint8_t type;
  uint8_t flags;
  uint8_t length;  // payload bytes
  uint32_t counter;
  uint16_t component;  // 0 is the bud itself
  uint8_t member;
  uint8_t value_type;
  uint8_t payload[MITTY_MAX_PAYLOAD];
} mitty_message_t;

// Computes the 8-byte tag over `len` bytes of frame. Returns false on failure.
typedef bool (*mitty_tag_fn)(void* ctx, const uint8_t* data, size_t len,
                             uint8_t tag[MITTY_TAG_SIZE]);

typedef enum {
  MITTY_OK = 0,
  MITTY_ERR_SIZE,     // too short, too long, or length does not match the frame
                      // size
  MITTY_ERR_VERSION,  // unsupported version
  MITTY_ERR_TAG,      // tag does not match. Drop the frame without replying.
  MITTY_ERR_ARGS,
} mitty_status_t;

// Writes the frame to `out` (at least MITTY_MAX_FRAME bytes) and sets *out_len.
mitty_status_t mitty_encode(const mitty_message_t* msg, mitty_tag_fn tag,
                            void* tag_ctx, uint8_t* out, size_t* out_len);

// Checks size, then tag, then version, so an unauthenticated frame never gets a
// reply. On MITTY_ERR_VERSION the header fields are still filled in so the
// caller can refuse it.
mitty_status_t mitty_decode(const uint8_t* in, size_t in_len, mitty_tag_fn tag,
                            void* tag_ctx, mitty_message_t* msg);

// Payload helpers (little-endian).
void mitty_put_u16(uint8_t* p, uint16_t v);
void mitty_put_u32(uint8_t* p, uint32_t v);
uint16_t mitty_get_u16(const uint8_t* p);
uint32_t mitty_get_u32(const uint8_t* p);

// Remembers the highest counter acted on for one sender (the counter rule in
// the format).
typedef struct {
  uint32_t highest;
  bool any;
} mitty_replay_t;

typedef enum {
  MITTY_REPLAY_NEW,
  MITTY_REPLAY_DUPLICATE,
  MITTY_REPLAY_OLD
} mitty_replay_result_t;

void mitty_replay_init(mitty_replay_t* r);
// NEW also records the counter. DUPLICATE should be acknowledged again but not
// acted on. OLD should be refused with MITTY_REFUSE_REPLAY.
mitty_replay_result_t mitty_replay_check(mitty_replay_t* r, uint32_t counter);

#ifdef __cplusplus
}
#endif
