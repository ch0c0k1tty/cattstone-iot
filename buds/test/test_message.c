// Host test for the frame codec. Build and run from the repo root:
//   cc -Wall -Wextra -Ibuds/src/protocol buds/test/test_message.c
//   buds/src/protocol/mitty_message.c -o /tmp/test_message && /tmp/test_message
#include <stdio.h>
#include <string.h>

#include "mitty_message.h"

static int checks = 0, failures = 0;
#define CHECK(cond)                                  \
  do {                                               \
    checks++;                                        \
    if (!(cond)) {                                   \
      failures++;                                    \
      printf("FAIL line %d: %s\n", __LINE__, #cond); \
    }                                                \
  } while (0)

// Stand-in tag: each byte is the sum of the frame bytes plus
// its index. Not secure.
static bool toy_tag(void* ctx, const uint8_t* data, size_t len,
                    uint8_t tag[MITTY_TAG_SIZE]) {
  (void)ctx;
  uint8_t sum = 0;
  for (size_t i = 0; i < len; i++) sum = (uint8_t)(sum + data[i]);
  for (int i = 0; i < MITTY_TAG_SIZE; i++) tag[i] = (uint8_t)(sum + i);
  return true;
}

static mitty_message_t example(void) {
  mitty_message_t m;
  memset(&m, 0, sizeof m);
  m.version = 1;
  m.type = MITTY_READING;
  m.length = 8;
  m.counter = 41;
  m.component = 4;
  m.member = 1;
  m.value_type = MITTY_VALUE_SCALED;
  mitty_put_u32(m.payload, 2000);
  mitty_put_u32(m.payload + 4, 23500);
  return m;
}

int main(void) {
  // The worked example in shared/message_format.md.
  const uint8_t expected[20] = {0x01, 0x10, 0x00, 0x08, 0x29, 0x00, 0x00,
                                0x00, 0x04, 0x00, 0x01, 0x04, 0xD0, 0x07,
                                0x00, 0x00, 0xCC, 0x5B, 0x00, 0x00};
  mitty_message_t m = example();
  uint8_t buf[MITTY_MAX_FRAME];
  size_t n = 0;
  CHECK(mitty_encode(&m, toy_tag, NULL, buf, &n) == MITTY_OK);
  CHECK(n == 28);
  CHECK(memcmp(buf, expected, sizeof expected) == 0);

  // Round trip.
  mitty_message_t back;
  CHECK(mitty_decode(buf, n, toy_tag, NULL, &back) == MITTY_OK);
  CHECK(back.counter == 41 && back.component == 4 && back.member == 1);
  CHECK(mitty_get_u32(back.payload) == 2000 &&
        mitty_get_u32(back.payload + 4) == 23500);

  // Bad tag: dropped.
  uint8_t bad[MITTY_MAX_FRAME];
  memcpy(bad, buf, n);
  bad[n - 1] ^= 1;
  CHECK(mitty_decode(bad, n, toy_tag, NULL, &back) == MITTY_ERR_TAG);
  memcpy(bad, buf, n);
  bad[12] ^= 1;  // body changed, tag unchanged
  CHECK(mitty_decode(bad, n, toy_tag, NULL, &back) == MITTY_ERR_TAG);

  // Sizes.
  CHECK(mitty_decode(buf, n - 1, toy_tag, NULL, &back) == MITTY_ERR_SIZE);
  CHECK(mitty_decode(buf, 19, toy_tag, NULL, &back) == MITTY_ERR_SIZE);
  uint8_t big[MITTY_MAX_FRAME + 1] = {0};
  CHECK(mitty_decode(big, sizeof big, toy_tag, NULL, &back) == MITTY_ERR_SIZE);
  m.length = MITTY_MAX_PAYLOAD + 1;
  CHECK(mitty_encode(&m, toy_tag, NULL, buf, &n) == MITTY_ERR_SIZE);
  m.length = MITTY_MAX_PAYLOAD;
  CHECK(mitty_encode(&m, toy_tag, NULL, buf, &n) == MITTY_OK &&
        n == MITTY_MAX_FRAME);

  // Unsupported version is reported only after the tag checks out.
  m = example();
  m.version = 2;
  CHECK(mitty_encode(&m, toy_tag, NULL, buf, &n) == MITTY_OK);
  CHECK(mitty_decode(buf, n, toy_tag, NULL, &back) == MITTY_ERR_VERSION);
  CHECK(back.counter == 41);

  // Counter rule.
  mitty_replay_t r;
  mitty_replay_init(&r);
  CHECK(mitty_replay_check(&r, 5) == MITTY_REPLAY_NEW);
  CHECK(mitty_replay_check(&r, 5) == MITTY_REPLAY_DUPLICATE);
  CHECK(mitty_replay_check(&r, 4) == MITTY_REPLAY_OLD);
  CHECK(mitty_replay_check(&r, 6) == MITTY_REPLAY_NEW);
  mitty_replay_init(&r);
  CHECK(mitty_replay_check(&r, 0) ==
        MITTY_REPLAY_NEW);  // counter 0 is valid as a first message

  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
