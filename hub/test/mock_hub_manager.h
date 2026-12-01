#ifndef CATTSTONE_IOT_HUB_TEST_MOCK_HUB_MANAGER_H
#define CATTSTONE_IOT_HUB_TEST_MOCK_HUB_MANAGER_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace mitty_test {

constexpr uint8_t kVersion = 1;
constexpr std::size_t kMaxFrameSize = 64;
constexpr std::size_t kHeaderSize = 12;
constexpr std::size_t kTagSize = 8;
constexpr std::size_t kMaxPayload = kMaxFrameSize - kHeaderSize - kTagSize;
constexpr uint8_t kHubFaultCommandUnconfirmed = 0xF0;

enum class MessageType : uint8_t {
  kHello = 0x01,
  kDescribe = 0x02,
  kReading = 0x10,
  kMoment = 0x11,
  kCommand = 0x20,
  kApplied = 0x21,
  kSync = 0x22,
  kAck = 0x30,
  kRefuse = 0x31,
  kFault = 0x40,
};

enum class ValueType : uint8_t {
  kUnknown = 0,
  kBool = 1,
  kNamed = 2,
  kInt = 3,
  kScaled = 4,
};

enum Flags : uint8_t {
  kAckRequired = 1 << 0,
  kRetransmit = 1 << 1,
  kFromHub = 1 << 2,
};

enum class RefuseReason : uint8_t {
  kUnsupportedVersion = 1,
  kUnknownComponentOrMember = 2,
  kValueOutOfRange = 3,
  kBlockedBySafeguard = 4,
  kComponentSilent = 5,
  kDuplicateOrOutdated = 6,
  kMalformed = 7,
};

enum class DecodeStatus {
  kOk,
  kBadLength,
  kBadTag,
  kBadVersion,
  kBadMessageType,
  kBadValue,
};

enum class CommandState {
  kPending,
  kAcknowledged,
  kApplied,
  kRefused,
  kFailed,
};

enum class SendResult {
  kSent,
  kNotPaired,
  kNotConnected,
  kUnknownComponent,
  kSilent,
};

struct Value {
  ValueType type = ValueType::kUnknown;
  int32_t number = 0;
};

inline Value UnknownValue() { return Value(); }
inline Value BoolValue(bool b) { return Value{ValueType::kBool, b ? 1 : 0}; }
inline Value NamedValue(uint8_t index) {
  return Value{ValueType::kNamed, index};
}
inline Value IntValue(int32_t n) { return Value{ValueType::kInt, n}; }
inline Value ScaledValue(int32_t thousandths) {
  return Value{ValueType::kScaled, thousandths};
}

inline bool operator==(const Value& a, const Value& b) {
  if (a.type != b.type) return false;
  return a.type == ValueType::kUnknown || a.number == b.number;
}
inline bool operator!=(const Value& a, const Value& b) { return !(a == b); }

struct SyncItem {
  uint8_t member = 0;
  Value value;
};

struct Message {
  uint8_t version = kVersion;
  MessageType type = MessageType::kAck;
  uint8_t flags = 0;
  uint32_t counter = 0;
  uint16_t component = 0;
  uint8_t member = 0;

  Value value;
  uint32_t age_ms = 0;
  uint16_t firmware = 0;
  uint8_t socket_count = 0;
  uint8_t socket = 0;
  uint16_t component_type = 0;
  uint32_t ref_counter = 0;
  uint8_t reason = 0;
  uint8_t fault_code = 0;
  std::vector<SyncItem> sync;
};

inline bool AckRequired(const Message& m) { return (m.flags & kAckRequired); }
inline bool Retransmit(const Message& m) { return (m.flags & kRetransmit); }
inline bool FromHub(const Message& m) { return (m.flags & kFromHub); }

struct DecodeResult {
  DecodeStatus status = DecodeStatus::kOk;
  Message message;
  uint32_t header_counter = 0;
};

class Frame {
 public:
  Frame() : data_(), size_(0), overflow_(false) {}

  void PushBack(uint8_t b) {
    if (size_ < kMaxFrameSize) {
      data_[size_++] = b;
    } else {
      overflow_ = true;
    }
  }

  void Append(const uint8_t* bytes, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) PushBack(bytes[i]);
  }

  std::size_t size() const { return size_; }
  bool empty() const { return size_ == 0; }
  bool overflowed() const { return overflow_; }
  const uint8_t* data() const { return data_.data(); }
  uint8_t& operator[](std::size_t i) { return data_[i]; }
  const uint8_t& operator[](std::size_t i) const { return data_[i]; }

 private:
  std::array<uint8_t, kMaxFrameSize> data_;
  std::size_t size_;
  bool overflow_;
};

using FrameTag = std::array<uint8_t, kTagSize>;

class MockCodec {
 public:
  explicit MockCodec(std::vector<uint8_t> key) : key_(std::move(key)) {}

  FrameTag ComputeTag(const uint8_t* bytes, std::size_t n) const {
    uint64_t h = 1469598103934665603ULL;
    for (std::size_t i = 0; i < key_.size(); ++i) {
      h ^= key_[i];
      h *= 1099511628211ULL;
    }
    for (std::size_t i = 0; i < n; ++i) {
      h ^= bytes[i];
      h *= 1099511628211ULL;
    }
    FrameTag out;
    for (std::size_t i = 0; i < kTagSize; ++i) {
      out[i] = static_cast<uint8_t>(h >> (8 * i));
    }
    return out;
  }

  Frame Encode(const Message& m) const {
    Frame payload;
    ValueType header_value_type = ValueType::kUnknown;
    switch (m.type) {
      case MessageType::kHello:
        Put16(&payload, m.firmware);
        payload.PushBack(m.socket_count);
        break;
      case MessageType::kDescribe:
        payload.PushBack(m.socket);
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
      case MessageType::kApplied:
        PutValue(&payload, m.value);
        header_value_type = m.value.type;
        break;
      case MessageType::kSync:
        payload.PushBack(static_cast<uint8_t>(m.sync.size()));
        for (std::size_t i = 0; i < m.sync.size(); ++i) {
          payload.PushBack(m.sync[i].member);
          payload.PushBack(static_cast<uint8_t>(m.sync[i].value.type));
          PutValue(&payload, m.sync[i].value);
        }
        break;
      case MessageType::kAck:
        Put32(&payload, m.ref_counter);
        break;
      case MessageType::kRefuse:
        Put32(&payload, m.ref_counter);
        payload.PushBack(m.reason);
        break;
      case MessageType::kFault:
        payload.PushBack(m.fault_code);
        break;
    }
    if (payload.overflowed() || payload.size() > kMaxPayload) return Frame();

    Frame frame;
    frame.PushBack(m.version);
    frame.PushBack(static_cast<uint8_t>(m.type));
    frame.PushBack(m.flags);
    frame.PushBack(static_cast<uint8_t>(payload.size()));
    Put32(&frame, m.counter);
    Put16(&frame, m.component);
    frame.PushBack(m.member);
    frame.PushBack(static_cast<uint8_t>(header_value_type));
    frame.Append(payload.data(), payload.size());
    const FrameTag tag = ComputeTag(frame.data(), frame.size());
    frame.Append(tag.data(), tag.size());
    return frame;
  }

  DecodeResult Decode(const Frame& frame) const {
    DecodeResult r;
    if (frame.size() >= 8) r.header_counter = Get32(&frame[4]);
    if (frame.size() < kHeaderSize + kTagSize) {
      r.status = DecodeStatus::kBadLength;
      return r;
    }
    const std::size_t length = frame[3];
    if (length > kMaxPayload ||
        frame.size() != kHeaderSize + length + kTagSize) {
      r.status = DecodeStatus::kBadLength;
      return r;
    }
    const FrameTag expected =
        ComputeTag(frame.data(), frame.size() - kTagSize);
    if (!std::equal(expected.begin(), expected.end(),
                    frame.data() + frame.size() - kTagSize)) {
      r.status = DecodeStatus::kBadTag;
      return r;
    }

    Message* m = &r.message;
    m->version = frame[0];
    if (m->version != kVersion) {
      r.status = DecodeStatus::kBadVersion;
      return r;
    }
    m->type = static_cast<MessageType>(frame[1]);
    m->flags = frame[2];
    m->counter = Get32(&frame[4]);
    m->component = Get16(&frame[8]);
    m->member = frame[10];

    Reader in(&frame[kHeaderSize], length);
    r.status = DecodePayload(frame[11], &in, m);
    return r;
  }

 private:
  class Reader {
   public:
    Reader(const uint8_t* p, std::size_t n) : p_(p), n_(n) {}

    uint8_t U8() { return Need(1) ? p_[pos_++] : 0; }

    uint16_t U16() {
      if (!Need(2)) return 0;
      const uint16_t x = Get16(p_ + pos_);
      pos_ += 2;
      return x;
    }

    uint32_t U32() {
      if (!Need(4)) return 0;
      const uint32_t x = Get32(p_ + pos_);
      pos_ += 4;
      return x;
    }

    bool ReadValue(uint8_t raw_type, Value* out) {
      if (raw_type > static_cast<uint8_t>(ValueType::kScaled)) return false;
      out->type = static_cast<ValueType>(raw_type);
      switch (out->type) {
        case ValueType::kUnknown:
          out->number = 0;
          break;
        case ValueType::kBool:
          out->number = U8();
          if (out->number > 1) return false;  // the spec allows only 0 or 1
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
    bool AtEnd() const { return pos_ == n_; }

   private:
    bool Need(std::size_t k) {
      if (pos_ + k > n_) {
        failed_ = true;
        return false;
      }
      return true;
    }

    const uint8_t* p_;
    std::size_t n_;
    std::size_t pos_ = 0;
    bool failed_ = false;
  };

  static DecodeStatus DecodePayload(uint8_t header_value_type, Reader* in,
                                    Message* m) {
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

  static void Put16(Frame* frame, uint16_t x) {
    frame->PushBack(static_cast<uint8_t>(x));
    frame->PushBack(static_cast<uint8_t>(x >> 8));
  }

  static void Put32(Frame* frame, uint32_t x) {
    for (int i = 0; i < 4; ++i) {
      frame->PushBack(static_cast<uint8_t>(x >> (8 * i)));
    }
  }

  static void PutValue(Frame* frame, const Value& value) {
    switch (value.type) {
      case ValueType::kUnknown:
        break;
      case ValueType::kBool:
      case ValueType::kNamed:
        frame->PushBack(static_cast<uint8_t>(value.number));
        break;
      case ValueType::kInt:
      case ValueType::kScaled:
        Put32(frame, static_cast<uint32_t>(value.number));
        break;
    }
  }

  static uint16_t Get16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
  }

  static uint32_t Get32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
  }

  std::vector<uint8_t> key_;
};

class LoopbackLink {
 public:
  void SendToHub(const Frame& frame) { Push(frame, &hub_faults_, &to_hub_); }
  bool ReceiveFromHub(Frame* frame) { return Pop(&to_bud_, frame); }

  void SendToBud(const Frame& frame) { Push(frame, &bud_faults_, &to_bud_); }
  bool ReceiveFromBud(Frame* frame) { return Pop(&to_hub_, frame); }

  void DropNextToHub(int n = 1) { hub_faults_.drop += n; }
  void DuplicateNextToHub(int n = 1) { hub_faults_.duplicate += n; }
  void DropNextToBud(int n = 1) { bud_faults_.drop += n; }
  void DuplicateNextToBud(int n = 1) { bud_faults_.duplicate += n; }

  void SwapFirstTwoToHub() {
    if (to_hub_.size() >= 2) std::swap(to_hub_[0], to_hub_[1]);
  }

  void CorruptByteToHub(std::size_t index) {
    if (to_hub_.empty() || index >= to_hub_.back().size()) return;
    to_hub_.back()[index] ^= 0xFF;
  }

  std::size_t PendingToHub() const { return to_hub_.size(); }
  std::size_t PendingToBud() const { return to_bud_.size(); }

 private:
  struct Faults {
    int drop = 0;
    int duplicate = 0;
  };

  static void Push(const Frame& frame, Faults* faults,
                   std::deque<Frame>* queue) {
    if (faults->drop > 0) {
      --faults->drop;
      return;
    }
    queue->push_back(frame);
    if (faults->duplicate > 0) {
      --faults->duplicate;
      queue->push_back(frame);
    }
  }

  static bool Pop(std::deque<Frame>* queue, Frame* out) {
    if (queue->empty()) return false;
    *out = queue->front();
    queue->pop_front();
    return true;
  }

  std::deque<Frame> to_hub_;
  std::deque<Frame> to_bud_;
  Faults hub_faults_;
  Faults bud_faults_;
};

struct PendingCommand {
  uint32_t counter = 0;
  uint16_t component = 0;
  uint8_t member = 0;
  Value desired;
  CommandState state = CommandState::kPending;
  uint8_t refuse_reason = 0;
  int resends = 0;
};

struct HubFault {
  uint8_t code = 0;
  uint16_t component = 0;
};

struct ReadingRecord {
  Value value;
  uint32_t age_ms = 0;
  uint64_t received_at_ms = 0;
  bool present = false;
};

class MockHubManager {
 public:
  explicit MockHubManager(std::vector<uint8_t> bud_key)
      : codec_(std::move(bud_key)) {}

  const MockCodec& codec() const { return codec_; }

  void OpenPairingWindow() { window_open_ = true; }
  void ClosePairingWindow() { window_open_ = false; }
  bool pairing_window_open() const { return window_open_; }

  bool PairBud() {
    if (!window_open_) return false;
    paired_ = true;
    window_open_ = false;
    return true;
  }
  bool paired() const { return paired_; }

  void Receive(const Frame& frame) {
    if (!paired_) {
      ++ignored_unpaired_;
      return;
    }
    const DecodeResult d = codec_.Decode(frame);
    last_status_ = d.status;
    switch (d.status) {
      case DecodeStatus::kBadTag:
        ++dropped_bad_tag_;
        return;
      case DecodeStatus::kBadLength:
      case DecodeStatus::kBadMessageType:
        Refuse(d.header_counter, RefuseReason::kMalformed);
        return;
      case DecodeStatus::kBadValue:
        Refuse(d.header_counter, RefuseReason::kValueOutOfRange);
        return;
      case DecodeStatus::kBadVersion:
        Refuse(d.header_counter, RefuseReason::kUnsupportedVersion);
        return;
      case DecodeStatus::kOk:
        break;
    }

    const Message& m = d.message;
    if (FromHub(m)) {
      ++dropped_reflected_;
      return;
    }
    // The counter rule covers every frame, ACK and REFUSE included, so a
    // replayed old reply cannot refresh the link or change a command.
    // Stale replies are dropped silently: answering a reply could loop.
    const bool reply =
        m.type == MessageType::kAck || m.type == MessageType::kRefuse;
    if (have_counter_ && m.counter <= highest_counter_) {
      if (reply) {
        ++stale_replies_ignored_;
        return;
      }
      if (m.counter < highest_counter_) {
        Refuse(m.counter, RefuseReason::kDuplicateOrOutdated);
        return;
      }
      ++duplicates_ignored_;
      if (AckRequired(m)) Ack(m.counter);
      return;
    }
    highest_counter_ = m.counter;
    have_counter_ = true;
    connected_ = true;
    last_heard_ms_ = now_ms_;
    if (m.type == MessageType::kAck) {
      OnAck(m);
      return;
    }
    if (m.type == MessageType::kRefuse) {
      OnRefuse(m);
      return;
    }
    received_.push_back(m);
    Dispatch(m);
  }

  void Poll(LoopbackLink* link) {
    Frame frame;
    while (link->ReceiveFromBud(&frame)) Receive(frame);
    const std::vector<Frame> out = TakeOutgoing();
    for (std::size_t i = 0; i < out.size(); ++i) link->SendToBud(out[i]);
  }

  SendResult SendCommand(uint16_t component, uint8_t member,
                         const Value& value) {
    if (!paired_) return SendResult::kNotPaired;
    if (!connected_) return SendResult::kNotConnected;
    if (components_.find(component) == components_.end()) {
      return SendResult::kUnknownComponent;
    }
    if (silent_.count(component) > 0) return SendResult::kSilent;

    Message m;
    m.type = MessageType::kCommand;
    m.flags = kAckRequired | kFromHub;
    m.counter = next_counter_++;
    m.component = component;
    m.member = member;
    m.value = value;
    Queue(m);

    PendingCommand p;
    p.counter = m.counter;
    p.component = component;
    p.member = member;
    p.desired = value;
    pending_.push_back(p);
    desired_[Key(component, member)] = value;
    return SendResult::kSent;
  }

  int RetryUnconfirmed(int max_resends) {
    int resent = 0;
    for (std::size_t i = 0; i < pending_.size(); ++i) {
      PendingCommand& p = pending_[i];
      if (p.state != CommandState::kPending &&
          p.state != CommandState::kAcknowledged) {
        continue;
      }
      if (p.resends >= max_resends) {
        p.state = CommandState::kFailed;
        faults_.push_back(HubFault{kHubFaultCommandUnconfirmed, p.component});
        continue;
      }
      Message m;
      m.type = MessageType::kCommand;
      m.flags = kAckRequired | kFromHub | kRetransmit;
      m.counter = p.counter;
      m.component = p.component;
      m.member = p.member;
      m.value = p.desired;
      Queue(m);
      ++p.resends;
      ++resent;
    }
    return resent;
  }

  void SendSync(const std::vector<SyncItem>& items) {
    Message m;
    m.type = MessageType::kSync;
    m.flags = kFromHub;
    m.counter = next_counter_++;
    m.sync = items;
    Queue(m);
    ++syncs_sent_;
  }

  void set_sync_items(const std::vector<SyncItem>& items) {
    sync_items_ = items;
  }

  std::vector<Frame> TakeOutgoing() {
    std::vector<Frame> out;
    out.swap(outbox_);
    return out;
  }

  const std::vector<Message>& sent() const { return sent_; }
  const std::vector<Message>& received() const { return received_; }

  std::vector<Message> SentOfType(MessageType type) const {
    return Filter(sent_, type);
  }
  std::vector<Message> ReceivedOfType(MessageType type) const {
    return Filter(received_, type);
  }

  void AdvanceClock(uint64_t ms) { now_ms_ += ms; }
  uint64_t now() const { return now_ms_; }

  bool CheckTimeout(uint64_t timeout_ms) {
    if (connected_ && now_ms_ - last_heard_ms_ > timeout_ms) {
      MarkBudLost();
      return true;
    }
    return false;
  }

  void MarkBudLost() {
    connected_ = false;
    session_synced_ = false;
  }
  bool connected() const { return connected_; }

  void SetSilent(uint16_t component, bool silent) {
    if (silent) {
      silent_.insert(component);
    } else {
      silent_.erase(component);
    }
  }

  void SetStalenessBound(uint16_t component, uint8_t member,
                         uint32_t bound_ms) {
    staleness_[Key(component, member)] = bound_ms;
  }

  void SetRange(uint16_t component, uint8_t member, int32_t min, int32_t max) {
    ranges_[Key(component, member)] = std::make_pair(min, max);
  }

  Value Reading(uint16_t component, uint8_t member) const {
    const auto it = readings_.find(Key(component, member));
    if (it == readings_.end() || !it->second.present) return UnknownValue();
    if (!connected_ || silent_.count(component) > 0) return UnknownValue();
    const auto bound = staleness_.find(Key(component, member));
    if (bound != staleness_.end()) {
      const uint64_t age =
          it->second.age_ms + (now_ms_ - it->second.received_at_ms);
      if (age > bound->second) return UnknownValue();
    }
    return it->second.value;
  }

  Value Desired(uint16_t component, uint8_t member) const {
    return Lookup(desired_, component, member);
  }
  Value Reported(uint16_t component, uint8_t member) const {
    return Lookup(reported_, component, member);
  }

  const std::vector<PendingCommand>& commands() const { return pending_; }
  const std::map<uint16_t, uint16_t>& components() const {
    return components_;
  }
  const std::vector<HubFault>& faults() const { return faults_; }
  const std::vector<Message>& moments() const { return moments_; }

  int duplicates_ignored() const { return duplicates_ignored_; }
  int stale_replies_ignored() const { return stale_replies_ignored_; }
  int dropped_bad_tag() const { return dropped_bad_tag_; }
  int dropped_reflected() const { return dropped_reflected_; }
  int ignored_unpaired() const { return ignored_unpaired_; }
  int syncs_sent() const { return syncs_sent_; }
  DecodeStatus last_status() const { return last_status_; }

 private:
  static uint32_t Key(uint16_t component, uint8_t member) {
    return (static_cast<uint32_t>(component) << 8) | member;
  }

  static std::vector<Message> Filter(const std::vector<Message>& messages,
                                     MessageType type) {
    std::vector<Message> out;
    for (std::size_t i = 0; i < messages.size(); ++i) {
      if (messages[i].type == type) out.push_back(messages[i]);
    }
    return out;
  }

  static Value Lookup(const std::map<uint32_t, Value>& values,
                      uint16_t component, uint8_t member) {
    const auto it = values.find(Key(component, member));
    return it == values.end() ? UnknownValue() : it->second;
  }

  void Queue(const Message& m) {
    const Frame frame = codec_.Encode(m);
    if (frame.empty()) return;
    sent_.push_back(m);
    outbox_.push_back(frame);
  }

  void Ack(uint32_t counter) {
    Message m;
    m.type = MessageType::kAck;
    m.flags = kFromHub;
    m.counter = next_counter_++;
    m.ref_counter = counter;
    Queue(m);
  }

  void Refuse(uint32_t counter, RefuseReason reason) {
    Message m;
    m.type = MessageType::kRefuse;
    m.flags = kFromHub;
    m.counter = next_counter_++;
    m.ref_counter = counter;
    m.reason = static_cast<uint8_t>(reason);
    Queue(m);
  }

  void Dispatch(const Message& m) {
    switch (m.type) {
      case MessageType::kHello:
        OnHello(m);
        break;
      case MessageType::kDescribe:
        OnDescribe(m);
        break;
      case MessageType::kReading:
        OnReading(m);
        break;
      case MessageType::kMoment:
        moments_.push_back(m);
        if (AckRequired(m)) Ack(m.counter);
        break;
      case MessageType::kApplied:
        OnApplied(m);
        break;
      case MessageType::kFault:
        faults_.push_back(HubFault{m.fault_code, m.component});
        if (AckRequired(m)) Ack(m.counter);
        break;
      default:
        Refuse(m.counter, RefuseReason::kMalformed);
        break;
    }
  }

  void OnHello(const Message& m) {
    session_synced_ = false;
    if (AckRequired(m)) Ack(m.counter);
    if (!components_.empty()) {
      SendSync(sync_items_);
      session_synced_ = true;
    }
  }

  void OnDescribe(const Message& m) {
    components_[m.component] = m.component_type;
    if (AckRequired(m)) Ack(m.counter);
    if (!session_synced_) {
      SendSync(sync_items_);
      session_synced_ = true;
    }
  }

  void OnReading(const Message& m) {
    if (components_.find(m.component) == components_.end()) {
      Refuse(m.counter, RefuseReason::kUnknownComponentOrMember);
      return;
    }
    const auto range = ranges_.find(Key(m.component, m.member));
    if (range != ranges_.end() && m.value.type != ValueType::kUnknown &&
        (m.value.number < range->second.first ||
         m.value.number > range->second.second)) {
      Refuse(m.counter, RefuseReason::kValueOutOfRange);
      return;
    }
    ReadingRecord record;
    record.value = m.value;
    record.age_ms = m.age_ms;
    record.received_at_ms = now_ms_;
    record.present = true;
    readings_[Key(m.component, m.member)] = record;
    if (AckRequired(m)) Ack(m.counter);
  }

  static bool Open(const PendingCommand& p) {
    return p.state == CommandState::kPending ||
           p.state == CommandState::kAcknowledged;
  }

  // Desired follows the newest open command; with none open it falls back
  // to what the bud last reported, so a refused or failed value is not kept.
  void RecomputeDesired(uint16_t component, uint8_t member) {
    const uint32_t key = Key(component, member);
    for (std::size_t i = pending_.size(); i-- > 0;) {
      const PendingCommand& p = pending_[i];
      if (Open(p) && p.component == component && p.member == member) {
        desired_[key] = p.desired;
        return;
      }
    }
    const auto reported = reported_.find(key);
    if (reported != reported_.end() &&
        reported->second.type != ValueType::kUnknown) {
      desired_[key] = reported->second;
    } else {
      desired_.erase(key);
    }
  }

  // APPLIED carries no reference counter, so it confirms only the open
  // commands that asked for the reported value. If none did, the bud drove
  // the hardware somewhere the hub did not ask for, and every open command
  // for that member has failed.
  void OnApplied(const Message& m) {
    reported_[Key(m.component, m.member)] = m.value;
    bool matched = false;
    for (std::size_t i = 0; i < pending_.size(); ++i) {
      PendingCommand& p = pending_[i];
      if (Open(p) && p.component == m.component && p.member == m.member &&
          p.desired == m.value) {
        p.state = CommandState::kApplied;
        matched = true;
      }
    }
    if (!matched) {
      for (std::size_t i = 0; i < pending_.size(); ++i) {
        PendingCommand& p = pending_[i];
        if (Open(p) && p.component == m.component && p.member == m.member) {
          p.state = CommandState::kFailed;
        }
      }
    }
    RecomputeDesired(m.component, m.member);
    if (AckRequired(m)) Ack(m.counter);
  }

  void OnAck(const Message& m) {
    for (std::size_t i = 0; i < pending_.size(); ++i) {
      if (pending_[i].counter == m.ref_counter &&
          pending_[i].state == CommandState::kPending) {
        pending_[i].state = CommandState::kAcknowledged;
      }
    }
  }

  // Only an open command can be refused; a late REFUSE must not undo one
  // that was already applied. The refused value stops being desired.
  void OnRefuse(const Message& m) {
    for (std::size_t i = 0; i < pending_.size(); ++i) {
      PendingCommand& p = pending_[i];
      if (p.counter == m.ref_counter && Open(p)) {
        p.state = CommandState::kRefused;
        p.refuse_reason = m.reason;
        RecomputeDesired(p.component, p.member);
      }
    }
  }

  MockCodec codec_;
  bool window_open_ = false;
  bool paired_ = false;
  bool connected_ = false;
  bool session_synced_ = false;
  uint64_t now_ms_ = 0;
  uint64_t last_heard_ms_ = 0;

  bool have_counter_ = false;
  uint32_t highest_counter_ = 0;
  uint32_t next_counter_ = 1;

  std::vector<Frame> outbox_;
  std::vector<Message> sent_;
  std::vector<Message> received_;
  std::vector<Message> moments_;
  std::vector<SyncItem> sync_items_;

  std::map<uint16_t, uint16_t> components_;
  std::set<uint16_t> silent_;
  std::map<uint32_t, ReadingRecord> readings_;
  std::map<uint32_t, uint32_t> staleness_;
  std::map<uint32_t, std::pair<int32_t, int32_t>> ranges_;
  std::map<uint32_t, Value> desired_;
  std::map<uint32_t, Value> reported_;
  std::vector<PendingCommand> pending_;
  std::vector<HubFault> faults_;

  int duplicates_ignored_ = 0;
  int stale_replies_ignored_ = 0;
  int dropped_bad_tag_ = 0;
  int dropped_reflected_ = 0;
  int ignored_unpaired_ = 0;
  int syncs_sent_ = 0;
  DecodeStatus last_status_ = DecodeStatus::kOk;
};

}  // namespace mitty_test

#endif  // CATTSTONE_IOT_HUB_TEST_MOCK_HUB_MANAGER_H
