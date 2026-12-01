// Checks the hub's frame codec against the mock codec in
// hub/test/mock_hub_manager.h, which the format's tests already cover.
#include "bud_frame.h"

#include <vector>

#include "../test/mock_hub_manager.h"
#include "check.h"

namespace {

namespace bud = mitty::bud;

const std::vector<uint8_t> kKey = {0x10, 0x20, 0x30, 0x40,
                                   0x50, 0x60, 0x70, 0x80};

mitty_test::Value ToMock(const bud::Value& v) {
  return mitty_test::Value{static_cast<mitty_test::ValueType>(v.type),
                           v.number};
}

mitty_test::Message ToMock(const bud::Message& m) {
  mitty_test::Message out;
  out.version = m.version;
  out.type = static_cast<mitty_test::MessageType>(m.type);
  out.flags = m.flags;
  out.counter = m.counter;
  out.component = m.component;
  out.member = m.member;
  out.value = ToMock(m.value);
  out.age_ms = m.age_ms;
  out.firmware = m.firmware;
  out.socket_count = m.socket_count;
  out.socket = m.socket;
  out.component_type = m.component_type;
  out.ref_counter = m.ref_counter;
  out.reason = m.reason;
  out.fault_code = m.fault_code;
  for (const bud::SyncItem& item : m.sync) {
    out.sync.push_back(mitty_test::SyncItem{item.member, ToMock(item.value)});
  }
  return out;
}

bud::Frame ToFrame(const mitty_test::Frame& f) {
  return bud::Frame(f.data(), f.data() + f.size());
}

mitty_test::Frame ToMockFrame(const bud::Frame& f) {
  mitty_test::Frame out;
  out.Append(f.data(), f.size());
  return out;
}

std::vector<bud::Message> Samples() {
  std::vector<bud::Message> all;
  bud::Message m;
  m.counter = 41;

  m.type = bud::MessageType::kHello;
  m.flags = bud::kAckRequired;
  m.firmware = 3;
  m.socket_count = 2;
  all.push_back(m);

  m = bud::Message();
  m.type = bud::MessageType::kDescribe;
  m.counter = 42;
  m.component = 7;
  m.socket = 1;
  m.component_type = 0x0003;
  all.push_back(m);

  m = bud::Message();
  m.type = bud::MessageType::kReading;
  m.counter = 43;
  m.component = 5;
  m.member = 1;
  m.age_ms = 250;
  m.value = bud::Value{bud::ValueType::kScaled, 27500};
  all.push_back(m);

  m.value = bud::Value{bud::ValueType::kScaled, -1200};
  all.push_back(m);

  m.value = bud::Value();
  all.push_back(m);

  m = bud::Message();
  m.type = bud::MessageType::kCommand;
  m.flags = bud::kAckRequired | bud::kFromHub | bud::kRetransmit;
  m.counter = 0xA1B2C3D4;
  m.component = 7;
  m.member = 1;
  m.value = bud::Value{bud::ValueType::kBool, 1};
  all.push_back(m);

  m.type = bud::MessageType::kApplied;
  m.flags = bud::kAckRequired;
  m.value = bud::Value{bud::ValueType::kBool, 0};
  all.push_back(m);

  m = bud::Message();
  m.type = bud::MessageType::kSync;
  m.flags = bud::kFromHub;
  all.push_back(m);

  m.sync.push_back(bud::SyncItem{1, bud::Value{bud::ValueType::kInt, 30}});
  m.sync.push_back(bud::SyncItem{2, bud::Value{bud::ValueType::kNamed, 4}});
  all.push_back(m);

  m = bud::Message();
  m.type = bud::MessageType::kAck;
  m.ref_counter = 99;
  all.push_back(m);

  m.type = bud::MessageType::kRefuse;
  m.reason = 4;
  all.push_back(m);

  m = bud::Message();
  m.type = bud::MessageType::kMoment;
  m.age_ms = 1000;
  all.push_back(m);

  m = bud::Message();
  m.type = bud::MessageType::kFault;
  m.fault_code = 0x12;
  all.push_back(m);
  return all;
}

bool SameMessage(const bud::Message& a, const mitty_test::Message& b) {
  const mitty_test::Message x = ToMock(a);
  if (x.sync.size() != b.sync.size()) return false;
  for (size_t i = 0; i < x.sync.size(); ++i) {
    if (x.sync[i].member != b.sync[i].member) return false;
    if (x.sync[i].value != b.sync[i].value) return false;
  }
  return x.version == b.version && x.type == b.type && x.flags == b.flags &&
         x.counter == b.counter && x.component == b.component &&
         x.member == b.member && x.value == b.value && x.age_ms == b.age_ms &&
         x.firmware == b.firmware && x.socket_count == b.socket_count &&
         x.socket == b.socket && x.component_type == b.component_type &&
         x.ref_counter == b.ref_counter && x.reason == b.reason &&
         x.fault_code == b.fault_code;
}

}  // namespace

int main() {
  const bud::FrameCodec codec(kKey);
  const mitty_test::MockCodec mock(kKey);

  mitty_check::Run("encodes the same bytes as the mock", [&] {
    for (const bud::Message& m : Samples()) {
      CHECK(codec.Encode(m) == ToFrame(mock.Encode(ToMock(m))));
    }
  });

  mitty_check::Run("decodes what the mock encodes", [&] {
    for (const bud::Message& m : Samples()) {
      const bud::DecodeResult r = codec.Decode(ToFrame(mock.Encode(ToMock(m))));
      CHECK(r.status == bud::DecodeStatus::kOk);
      CHECK(SameMessage(r.message, ToMock(m)));
    }
  });

  mitty_check::Run("the mock decodes what the hub encodes", [&] {
    for (const bud::Message& m : Samples()) {
      const mitty_test::DecodeResult r =
          mock.Decode(ToMockFrame(codec.Encode(m)));
      CHECK(r.status == mitty_test::DecodeStatus::kOk);
      CHECK(SameMessage(m, r.message));
    }
  });

  mitty_check::Run("rejects bad frames like the mock", [&] {
    bud::Message m = Samples()[2];
    const bud::Frame good = codec.Encode(m);

    bud::Frame bad = good;
    bad[13] ^= 0x01;
    CHECK(codec.Decode(bad).status == bud::DecodeStatus::kBadTag);
    CHECK(codec.Decode(bad).header_counter == 43);

    bad = good;
    bad.pop_back();
    CHECK(codec.Decode(bad).status == bud::DecodeStatus::kBadLength);
    CHECK(codec.Decode(bud::Frame(good.begin(), good.begin() + 10)).status ==
          bud::DecodeStatus::kBadLength);

    const bud::FrameCodec other({1, 2, 3});
    CHECK(other.Decode(good).status == bud::DecodeStatus::kBadTag);

    m.version = 2;
    CHECK(codec.Decode(codec.Encode(m)).status ==
          bud::DecodeStatus::kBadVersion);

    m = Samples()[5];
    m.value.number = 2;  // a bool must be 0 or 1
    CHECK(codec.Decode(codec.Encode(m)).status == bud::DecodeStatus::kBadValue);

    m.value = bud::Value{static_cast<bud::ValueType>(9), 0};
    CHECK(codec.Decode(codec.Encode(m)).status == bud::DecodeStatus::kBadValue);

    m = Samples()[0];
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
    std::vector<uint8_t> key;
    CHECK(bud::ParseHexKey("00aBff10", &key));
    CHECK((key == std::vector<uint8_t>{0x00, 0xAB, 0xFF, 0x10}));
    CHECK(!bud::ParseHexKey("", &key));
    CHECK(!bud::ParseHexKey("abc", &key));
    CHECK(!bud::ParseHexKey("zz", &key));
  });

  return mitty_check::Finish();
}
