#include "bud_frame.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>

#include <algorithm>
#include <utility>

namespace mitty {
namespace bud {
namespace {

void Put16(Frame* frame, uint16_t x) {
  frame->push_back(static_cast<uint8_t>(x));
  frame->push_back(static_cast<uint8_t>(x >> 8));
}

void Put32(Frame* frame, uint32_t x) {
  for (int i = 0; i < 4; ++i)
    frame->push_back(static_cast<uint8_t>(x >> (8 * i)));
}

void PutValue(Frame* frame, const Value& value) {
  switch (value.type) {
    case ValueType::kUnknown:
      break;
    case ValueType::kBool:
    case ValueType::kNamed:
      frame->push_back(static_cast<uint8_t>(value.number));
      break;
    case ValueType::kInt:
    case ValueType::kScaled:
      Put32(frame, static_cast<uint32_t>(value.number));
      break;
  }
}

uint16_t Get16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t Get32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

// Reads a payload. A read past the end returns 0 and marks the reader failed.
class Reader {
 public:
  Reader(const uint8_t* data, size_t size) : data_(data), size_(size) {}

  uint8_t U8() { return Need(1) ? data_[pos_++] : 0; }

  uint16_t U16() {
    if (!Need(2)) return 0;
    const uint16_t x = Get16(data_ + pos_);
    pos_ += 2;
    return x;
  }

  uint32_t U32() {
    if (!Need(4)) return 0;
    const uint32_t x = Get32(data_ + pos_);
    pos_ += 4;
    return x;
  }

  // Returns false for a value type or a bool the format doesn't allow.
  bool ReadValue(uint8_t raw_type, Value* out) {
    if (raw_type > static_cast<uint8_t>(ValueType::kScaled)) return false;
    out->type = static_cast<ValueType>(raw_type);
    switch (out->type) {
      case ValueType::kUnknown:
        out->number = 0;
        break;
      case ValueType::kBool:
        out->number = U8();
        if (out->number > 1) return false;
        break;
      case ValueType::kNamed:
        out->number = U8();
        break;
      case ValueType::kInt:
      case ValueType::kScaled:
        out->number = static_cast<int32_t>(U32());
        break;
    }
    return true;
  }

  bool failed() const { return failed_; }
  bool AtEnd() const { return pos_ == size_; }

 private:
  bool Need(size_t n) {
    if (pos_ + n > size_) {
      failed_ = true;
      return false;
    }
    return true;
  }

  const uint8_t* data_;
  size_t size_;
  size_t pos_ = 0;
  bool failed_ = false;
};

DecodeStatus DecodePayload(uint8_t header_value_type, Reader* in, Message* m) {
  bool ok = true;
  switch (m->type) {
    case MessageType::kHello:
      m->firmware = in->U16();
      m->socket_count = in->U8();
      break;
    case MessageType::kDescribe:
      m->socket = in->U8();
      m->component_type = in->U16();
      break;
    case MessageType::kReading:
      m->age_ms = in->U32();
      ok = in->ReadValue(header_value_type, &m->value);
      break;
    case MessageType::kMoment:
      m->age_ms = in->U32();
      break;
    case MessageType::kCommand:
      ok = in->ReadValue(header_value_type, &m->value);
      if (ok && !in->AtEnd()) m->duration_s = in->U16();
      break;
    case MessageType::kApplied:
      ok = in->ReadValue(header_value_type, &m->value);
      break;
    case MessageType::kSync: {
      const uint8_t count = in->U8();
      for (uint8_t i = 0; ok && i < count; ++i) {
        SyncItem item;
        item.member = in->U8();
        const uint8_t value_type = in->U8();
        ok = in->ReadValue(value_type, &item.value);
        m->sync.push_back(item);
      }
      break;
    }
    case MessageType::kAck:
      m->ref_counter = in->U32();
      break;
    case MessageType::kRefuse:
      m->ref_counter = in->U32();
      m->reason = in->U8();
      break;
    case MessageType::kFault:
      m->fault_code = in->U8();
      break;
    default:
      return DecodeStatus::kBadMessageType;
  }
  if (!ok) return DecodeStatus::kBadValue;
  if (in->failed() || !in->AtEnd()) return DecodeStatus::kBadLength;
  return DecodeStatus::kOk;
}

int HexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace

FrameCodec::FrameCodec(std::vector<uint8_t> key) : key_(std::move(key)) {}

void FrameCodec::ComputeTag(const uint8_t* bytes, size_t size,
                            uint8_t* out) const {
  uint8_t full[EVP_MAX_MD_SIZE];
  unsigned int full_size = 0;
  HMAC(EVP_sha256(), key_.data(), static_cast<int>(key_.size()), bytes, size,
       full, &full_size);
  std::copy(full, full + kTagSize, out);
}

Frame FrameCodec::Encode(const Message& m) const {
  Frame payload;
  ValueType header_value_type = ValueType::kUnknown;
  switch (m.type) {
    case MessageType::kHello:
      Put16(&payload, m.firmware);
      payload.push_back(m.socket_count);
      break;
    case MessageType::kDescribe:
      payload.push_back(m.socket);
      Put16(&payload, m.component_type);
      break;
    case MessageType::kReading:
      Put32(&payload, m.age_ms);
      PutValue(&payload, m.value);
      header_value_type = m.value.type;
      break;
    case MessageType::kMoment:
      Put32(&payload, m.age_ms);
      break;
    case MessageType::kCommand:
      PutValue(&payload, m.value);
      header_value_type = m.value.type;
      if (m.duration_s > 0) Put16(&payload, m.duration_s);
      break;
    case MessageType::kApplied:
      PutValue(&payload, m.value);
      header_value_type = m.value.type;
      break;
    case MessageType::kSync:
      payload.push_back(static_cast<uint8_t>(m.sync.size()));
      for (const SyncItem& item : m.sync) {
        payload.push_back(item.member);
        payload.push_back(static_cast<uint8_t>(item.value.type));
        PutValue(&payload, item.value);
      }
      break;
    case MessageType::kAck:
      Put32(&payload, m.ref_counter);
      break;
    case MessageType::kRefuse:
      Put32(&payload, m.ref_counter);
      payload.push_back(m.reason);
      break;
    case MessageType::kFault:
      payload.push_back(m.fault_code);
      break;
  }
  if (payload.size() > kMaxPayload) return Frame();

  Frame frame;
  frame.reserve(kHeaderSize + payload.size() + kTagSize);
  frame.push_back(m.version);
  frame.push_back(static_cast<uint8_t>(m.type));
  frame.push_back(m.flags);
  frame.push_back(static_cast<uint8_t>(payload.size()));
  Put32(&frame, m.counter);
  Put16(&frame, m.component);
  frame.push_back(m.member);
  frame.push_back(static_cast<uint8_t>(header_value_type));
  frame.insert(frame.end(), payload.begin(), payload.end());
  uint8_t tag[kTagSize];
  ComputeTag(frame.data(), frame.size(), tag);
  frame.insert(frame.end(), tag, tag + kTagSize);
  return frame;
}

DecodeResult FrameCodec::Decode(const uint8_t* data, size_t size) const {
  DecodeResult r;
  if (size >= 8) r.header_counter = Get32(data + 4);
  if (size < kHeaderSize + kTagSize) {
    r.status = DecodeStatus::kBadLength;
    return r;
  }
  const size_t length = data[3];
  if (length > kMaxPayload || size != kHeaderSize + length + kTagSize) {
    r.status = DecodeStatus::kBadLength;
    return r;
  }
  uint8_t expected[kTagSize];
  ComputeTag(data, size - kTagSize, expected);
  if (!std::equal(expected, expected + kTagSize, data + size - kTagSize)) {
    r.status = DecodeStatus::kBadTag;
    return r;
  }

  Message* m = &r.message;
  m->version = data[0];
  if (m->version != kVersion) {
    r.status = DecodeStatus::kBadVersion;
    return r;
  }
  m->type = static_cast<MessageType>(data[1]);
  m->flags = data[2];
  m->counter = Get32(data + 4);
  m->component = Get16(data + 8);
  m->member = data[10];

  Reader in(data + kHeaderSize, length);
  r.status = DecodePayload(data[11], &in, m);
  return r;
}

bool ParseHexKey(const std::string& hex, std::vector<uint8_t>* key) {
  if (hex.empty() || hex.size() % 2 != 0) return false;
  std::vector<uint8_t> out;
  for (size_t i = 0; i < hex.size(); i += 2) {
    const int hi = HexDigit(hex[i]);
    const int lo = HexDigit(hex[i + 1]);
    if (hi < 0 || lo < 0) return false;
    out.push_back(static_cast<uint8_t>(hi * 16 + lo));
  }
  *key = std::move(out);
  return true;
}

const char* RefuseReasonName(uint8_t reason) {
  switch (static_cast<RefuseReason>(reason)) {
    case RefuseReason::kUnsupportedVersion:
      return "unsupported_version";
    case RefuseReason::kUnknownComponentOrMember:
      return "unknown_component_or_member";
    case RefuseReason::kValueOutOfRange:
      return "value_out_of_range";
    case RefuseReason::kBlockedBySafeguard:
      return "blocked_by_safeguard";
    case RefuseReason::kComponentSilent:
      return "component_silent";
    case RefuseReason::kDuplicateOrOutdated:
      return "duplicate_or_outdated";
    case RefuseReason::kMalformed:
      return "malformed";
  }
  return "unknown_reason";
}

}  // namespace bud
}  // namespace mitty
