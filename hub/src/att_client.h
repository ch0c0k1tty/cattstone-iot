// A minimal ATT client (the protocol under GATT) for the Mitty bud service.
//
// It works over any connected socket that carries one ATT PDU per read and
// write, such as a Linux L2CAP ATT socket. Tests use a socketpair.
#ifndef MITTY_HUB_SRC_ATT_CLIENT_H_
#define MITTY_HUB_SRC_ATT_CLIENT_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace mitty {
namespace ble {

using Uuid128 = std::array<uint8_t, 16>;  // little-endian, as ATT sends it

// Parses "6d697474-7900-4000-8000-000000000001".
bool ParseUuid(const std::string& text, Uuid128* out);

// The UUIDs from shared/ble_transport.md. One characteristic carries frames
// both ways: the hub writes to it, and the bud notifies it.
Uuid128 BudServiceUuid();
Uuid128 FrameUuid();

constexpr uint16_t kRequestedMtu = 247;
// A 64-byte frame needs 3 more bytes for the ATT header.
constexpr uint16_t kMinimumMtu = 67;

class AttClient {
 public:
  using FrameHandler = std::function<void(const uint8_t* data, size_t size)>;

  // Does not take ownership of `fd`.
  explicit AttClient(int fd);
  ~AttClient();
  AttClient(const AttClient&) = delete;
  AttClient& operator=(const AttClient&) = delete;

  // Sets the MTU, finds the bud service and its frame characteristic, and
  // turns on notifications. Returns "" on success, or what went wrong.
  // Frames that arrive during setup go to `on_frame`.
  std::string Setup(int timeout_ms, const FrameHandler& on_frame);

  // Queues a frame for the bud. Safe to call from any thread.
  void Enqueue(std::vector<uint8_t> frame);
  // Wakes up Pump() early, for example to stop. Safe from any thread.
  void Wake();

  // Sends queued frames and handles what the bud sends for up to
  // `timeout_ms`. Returns false when the link is gone.
  bool Pump(int timeout_ms, const FrameHandler& on_frame);

  uint16_t mtu() const { return mtu_; }
  bool uses_write_without_response() const { return write_command_; }

 private:
  // Takes a size the bud gave. Both sides use the smallest size either named.
  void LimitMtu(uint16_t theirs);
  bool SendPdu(const std::vector<uint8_t>& pdu);
  // Waits for one PDU or a wake-up. Returns -1 on link failure, 0 on timeout
  // or wake-up, and 1 when `pdu` is filled.
  int ReadPdu(int timeout_ms, std::vector<uint8_t>* pdu);
  // Handles notifications and the bud's own requests. Returns true if `pdu`
  // is a response or error response, which is left for the caller.
  bool HandleIncoming(const std::vector<uint8_t>& pdu,
                      const FrameHandler& on_frame);
  // Sends a request and waits for its response or error. Returns "" on
  // success, or an error message. Sets *att_error for error responses.
  std::string Transact(const std::vector<uint8_t>& request,
                       uint8_t response_opcode, int64_t deadline_ms,
                       const FrameHandler& on_frame,
                       std::vector<uint8_t>* response, uint8_t* att_error);
  void FlushOutbox();

  const int fd_;
  int wake_[2] = {-1, -1};
  uint16_t mtu_ = 23;
  bool mtu_agreed_ = false;
  uint16_t frame_handle_ = 0;
  bool write_command_ = false;
  bool request_in_flight_ = false;  // a Write Request waiting for a response
  int64_t request_sent_ms_ = 0;

  std::mutex mu_;
  std::deque<std::vector<uint8_t>> outbox_;
};

}  // namespace ble
}  // namespace mitty

#endif  // MITTY_HUB_SRC_ATT_CLIENT_H_
