// Checks the hub's frame codec against the bud's own codec in
// buds/src/protocol/mitty_message.c, with the bud firmware's HMAC-SHA256 tag.
#include "bud_frame.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>

#include <cstring>
#include <vector>

#include "../../buds/src/protocol/mitty_message.h"
#include "check.h"

namespace {

namespace bud = mitty::bud;

// The demo bud's key, "mitty-demo-key01".
const std::vector<uint8_t> kKey = {'m', 'i', 't', 't', 'y', '-', 'd', 'e',
                                   'm', 'o', '-', 'k', 'e', 'y', '0', '1'};

// The tag as the bud computes it: HMAC-SHA256 with its key, cut to 8 bytes.
bool BudTag(void* ctx, const uint8_t* data, size_t len,
            uint8_t tag[MITTY_TAG_SIZE]) {
  const auto* key = static_cast<const std::vector<uint8_t>*>(ctx);
  uint8_t full[EVP_MAX_MD_SIZE];
  unsigned int size = 0;
  if (!HMAC(EVP_sha256(), key->data(), static_cast<int>(key->size()), data, len,
            full, &size)) {
    return false;
  }
  std::memcpy(tag, full, MITTY_TAG_SIZE);
  return true;
}

// Encodes with the bud's codec.
bud::Frame BudEncode(const mitty_message_t& m) {
  uint8_t out[MITTY_MAX_FRAME];
  size_t len = 0;
  auto* key = const_cast<std::vector<uint8_t>*>(&kKey);
  if (mitty_encode(&m, BudTag, key, out, &len) != MITTY_OK) return {};
  return bud::Frame(out, out + len);
}

mitty_message_t Blank(uint8_t type, uint32_t counter, uint16_t component,
                      uint8_t member) {
  mitty_message_t m;
  std::memset(&m, 0, sizeof m);
  m.version = MITTY_VERSION;
  m.type = type;
  m.counter = counter;
  m.component = component;
  m.member = member;
  return m;
}

std::vector<bud::Message> HubSamples() {
  std::vector<bud::Message> all;
  bud::Message m;
  m.type = bud::MessageType::kCommand;
  m.flags = bud::kAckRequired | bud::kFromHub;
  m.counter = 0xA1B2C3D4;
  m.component = 5;
  m.member = 1;
  m.value = bud::Value{bud::ValueType::kBool, 1};
  m.duration_s = 10;
  all.push_back(m);

  m.flags |= bud::kRetransmit;
  m.value.number = 0;
  m.duration_s = 0;
  all.push_back(m);

  m = bud::Message();
  m.type = bud::MessageType::kSync;
  m.flags = bud::kFromHub;
  m.counter = 7;
  all.push_back(m);

  m = bud::Message();
  m.type = bud::MessageType::kAck;
  m.flags = bud::kFromHub;
  m.counter = 8;
  m.ref_counter = 99;
  all.push_back(m);

  m.type = bud::MessageType::kRefuse;
  m.counter = 9;
  m.reason = 4;
  all.push_back(m);
  return all;
}

}  // namespace

int main() {
  const bud::FrameCodec codec(kKey);
  auto* key = const_cast<std::vector<uint8_t>*>(&kKey);

  mitty_check::Run("the test's tag is HMAC-SHA256 (RFC 4231, case 2)", [] {
    std::vector<uint8_t> jefe = {'J', 'e', 'f', 'e'};
    const char* data = "what do ya want for nothing?";
    uint8_t tag[MITTY_TAG_SIZE];
    CHECK(BudTag(&jefe, reinterpret_cast<const uint8_t*>(data),
                 std::strlen(data), tag));
    const uint8_t want[] = {0x5b, 0xdc, 0xc1, 0x46, 0xbf, 0x60, 0x75, 0x4e};
    CHECK(std::memcmp(tag, want, sizeof want) == 0);
  });

  mitty_check::Run("the bud decodes what the hub sends, tag included", [&] {
    for (const bud::Message& m : HubSamples()) {
      const bud::Frame f = codec.Encode(m);
      mitty_message_t got;
      CHECK(mitty_decode(f.data(), f.size(), BudTag, key, &got) == MITTY_OK);
      CHECK(got.type == static_cast<uint8_t>(m.type));
      CHECK(got.flags == m.flags);
      CHECK(got.counter == m.counter);
      CHECK(got.component == m.component);
      CHECK(got.member == m.member);
      // Re-encoding with the bud's codec gives the same bytes.
      CHECK(BudEncode(got) == f);
    }
  });

  mitty_check::Run("COMMAND has the shape the bud accepts", [&] {
    const std::vector<bud::Message> samples = HubSamples();
    mitty_message_t on, off;
    const bud::Frame on_frame = codec.Encode(samples[0]);
    const bud::Frame off_frame = codec.Encode(samples[1]);
    mitty_decode(on_frame.data(), on_frame.size(), BudTag, key, &on);
    mitty_decode(off_frame.data(), off_frame.size(), BudTag, key, &off);
    // bud_link.cpp: a bool, then an optional u16 run time in seconds.
    CHECK(on.value_type == MITTY_VALUE_BOOL);
    CHECK(on.length == 3 && on.payload[0] == 1);
    CHECK(mitty_get_u16(on.payload + 1) == 10);
    CHECK(off.value_type == MITTY_VALUE_BOOL);
    CHECK(off.length == 1 && off.payload[0] == 0);
  });

  mitty_check::Run("the hub decodes what the demo bud sends", [&] {
    // Built as buds/src/ble/bud_link.cpp builds them.
    mitty_message_t hello = Blank(MITTY_HELLO, 40, 0, 0);
    mitty_put_u16(hello.payload, 3);
    hello.payload[2] = 2;
    hello.length = 3;
    bud::DecodeResult r = codec.Decode(BudEncode(hello));
    CHECK(r.status == bud::DecodeStatus::kOk);
    CHECK(r.message.type == bud::MessageType::kHello);
    CHECK(r.message.firmware == 3 && r.message.socket_count == 2);

    mitty_message_t describe = Blank(MITTY_DESCRIBE, 41, 5, 0);
    describe.payload[0] = 1;
    mitty_put_u16(describe.payload + 1, 2);
    describe.length = 3;
    r = codec.Decode(BudEncode(describe));
    CHECK(r.status == bud::DecodeStatus::kOk);
    CHECK(r.message.component == 5 && r.message.socket == 1);
    CHECK(r.message.component_type == 2);

    mitty_message_t reading = Blank(MITTY_READING, 42, 4, 1);
    mitty_put_u32(reading.payload, 250);
    reading.value_type = MITTY_VALUE_SCALED;
    mitty_put_u32(reading.payload + 4, 27500);
    reading.length = 8;
    r = codec.Decode(BudEncode(reading));
    CHECK(r.status == bud::DecodeStatus::kOk);
    CHECK(r.message.age_ms == 250);
    CHECK(r.message.value.type == bud::ValueType::kScaled);
    CHECK(r.message.value.number == 27500);

    mitty_message_t unknown = Blank(MITTY_READING, 43, 4, 1);
    mitty_put_u32(unknown.payload, 0);
    unknown.value_type = MITTY_VALUE_UNKNOWN;
    unknown.length = 4;
    r = codec.Decode(BudEncode(unknown));
    CHECK(r.status == bud::DecodeStatus::kOk);
    CHECK(r.message.value.type == bud::ValueType::kUnknown);

    mitty_message_t applied = Blank(MITTY_APPLIED, 44, 5, 1);
    applied.flags = MITTY_FLAG_ACK_REQUIRED | MITTY_FLAG_RETRANSMIT;
    applied.value_type = MITTY_VALUE_BOOL;
    applied.payload[0] = 1;
    applied.length = 1;
    r = codec.Decode(BudEncode(applied));
    CHECK(r.status == bud::DecodeStatus::kOk);
    CHECK(r.message.flags == (bud::kAckRequired | bud::kRetransmit));
    CHECK(r.message.value.number == 1);

    mitty_message_t ack = Blank(MITTY_ACK, 45, 0, 0);
    mitty_put_u32(ack.payload, 0xA1B2C3D4);
    ack.length = 4;
    r = codec.Decode(BudEncode(ack));
    CHECK(r.status == bud::DecodeStatus::kOk);
    CHECK(r.message.ref_counter == 0xA1B2C3D4);

    mitty_message_t refuse = Blank(MITTY_REFUSE, 46, 0, 0);
    mitty_put_u32(refuse.payload, 0xA1B2C3D4);
    refuse.payload[4] = MITTY_REFUSE_BAD_VALUE;
    refuse.length = 5;
    r = codec.Decode(BudEncode(refuse));
    CHECK(r.status == bud::DecodeStatus::kOk);
    CHECK(r.message.reason == MITTY_REFUSE_BAD_VALUE);
  });

  mitty_check::Run("rejects bad frames", [&] {
    bud::Message m = HubSamples()[0];
    const bud::Frame good = codec.Encode(m);

    bud::Frame bad = good;
    bad[13] ^= 0x01;
    CHECK(codec.Decode(bad).status == bud::DecodeStatus::kBadTag);
    CHECK(codec.Decode(bad).header_counter == 0xA1B2C3D4);

    bad = good;
    bad.pop_back();
    CHECK(codec.Decode(bad).status == bud::DecodeStatus::kBadLength);
    CHECK(codec.Decode(bud::Frame(good.begin(), good.begin() + 10)).status ==
          bud::DecodeStatus::kBadLength);

    std::vector<uint8_t> other_key = kKey;
    other_key[0] ^= 1;
    CHECK(bud::FrameCodec(other_key).Decode(good).status ==
          bud::DecodeStatus::kBadTag);

    m.version = 2;
    CHECK(codec.Decode(codec.Encode(m)).status ==
          bud::DecodeStatus::kBadVersion);

    m = HubSamples()[0];
    m.value.number = 2;  // a bool must be 0 or 1
    CHECK(codec.Decode(codec.Encode(m)).status == bud::DecodeStatus::kBadValue);

    m.value = bud::Value{static_cast<bud::ValueType>(9), 0};
    CHECK(codec.Decode(codec.Encode(m)).status == bud::DecodeStatus::kBadValue);

    m = HubSamples()[2];
    m.type = static_cast<bud::MessageType>(0x77);
    CHECK(codec.Decode(codec.Encode(m)).status ==
          bud::DecodeStatus::kBadMessageType);
  });

  mitty_check::Run("refuses a payload that doesn't fit", [&] {
    bud::Message m;
    m.type = bud::MessageType::kSync;
    for (int i = 0; i < 8; ++i) {
      m.sync.push_back(bud::SyncItem{1, bud::Value{bud::ValueType::kInt, i}});
    }
    CHECK(codec.Encode(m).empty());
    m.sync.resize(6);  // 1 + 6 * 6 = 37 bytes, under the 44-byte limit
    CHECK(!codec.Encode(m).empty());
    CHECK(codec.Encode(m).size() <= bud::kMaxFrameSize);
  });

  mitty_check::Run("parses hex keys", [&] {
    std::vector<uint8_t> parsed;
    CHECK(bud::ParseHexKey("00aBff10", &parsed));
    CHECK((parsed == std::vector<uint8_t>{0x00, 0xAB, 0xFF, 0x10}));
    CHECK(!bud::ParseHexKey("", &parsed));
    CHECK(!bud::ParseHexKey("abc", &parsed));
    CHECK(!bud::ParseHexKey("zz", &parsed));
    CHECK(bud::ParseHexKey("6d697474792d64656d6f2d6b65793031", &parsed));
    CHECK(parsed == kKey);
  });

  return mitty_check::Finish();
}
