// Encodes and decodes the bud frames in shared/message_format.md, with the
// tag the bud firmware uses: HMAC-SHA256 with the bud's key, cut to 8 bytes.
#ifndef MITTY_HUB_SRC_BUD_FRAME_H_
#define MITTY_HUB_SRC_BUD_FRAME_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mitty {
namespace bud {

constexpr uint8_t kVersion = 1;
constexpr size_t kMaxFrameSize = 64;
constexpr size_t kHeaderSize = 12;
constexpr size_t kTagSize = 8;
constexpr size_t kMaxPayload = kMaxFrameSize - kHeaderSize - kTagSize;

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

struct Value {
  ValueType type = ValueType::kUnknown;
  int32_t number = 0;
};

struct SyncItem {
  uint8_t member = 0;
  Value value;
};

// One frame's fields. Only the fields for `type` are used.
struct Message {
  uint8_t version = kVersion;
  MessageType type = MessageType::kAck;
  uint8_t flags = 0;
  uint32_t counter = 0;
  uint16_t component = 0;
  uint8_t member = 0;

  Value value;                  // READING, COMMAND, APPLIED
  uint16_t duration_s = 0;      // COMMAND: how long to run, 0 for none
  uint32_t age_ms = 0;          // READING, MOMENT
  uint16_t firmware = 0;        // HELLO
  uint8_t socket_count = 0;     // HELLO
  uint8_t socket = 0;           // DESCRIBE
  uint16_t component_type = 0;  // DESCRIBE
  uint32_t ref_counter = 0;     // ACK, REFUSE
  uint8_t reason = 0;           // REFUSE
  uint8_t fault_code = 0;       // FAULT
  std::vector<SyncItem> sync;   // SYNC
};

struct DecodeResult {
  DecodeStatus status = DecodeStatus::kOk;
  Message message;
  // The counter from the header, when the frame is long enough to have one.
  // A REFUSE of a bad frame points at it.
  uint32_t header_counter = 0;
};

using Frame = std::vector<uint8_t>;

class FrameCodec {
 public:
  explicit FrameCodec(std::vector<uint8_t> key);

  // Returns an empty frame if the payload doesn't fit in kMaxPayload.
  Frame Encode(const Message& message) const;
  DecodeResult Decode(const uint8_t* data, size_t size) const;
  DecodeResult Decode(const Frame& frame) const {
    return Decode(frame.data(), frame.size());
  }

 private:
  void ComputeTag(const uint8_t* bytes, size_t size, uint8_t* out) const;

  std::vector<uint8_t> key_;
};

// The length of a bud's key, in bytes.
constexpr size_t kKeySize = 16;

// Parses a key written as hex, such as "00112233aabbccdd". Returns false for
// an empty string, an odd number of digits, or a character that isn't hex.
bool ParseHexKey(const std::string& hex, std::vector<uint8_t>* key);

// A short name for a REFUSE reason, such as "blocked_by_safeguard".
const char* RefuseReasonName(uint8_t reason);

}  // namespace bud
}  // namespace mitty

#endif  // MITTY_HUB_SRC_BUD_FRAME_H_
