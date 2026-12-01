// Connects the hub to one bud over Bluetooth Low Energy, using a Linux L2CAP
// ATT socket. No BlueZ library is needed. Other systems get a clear error.
#ifndef MITTY_HUB_SRC_BLE_LINUX_H_
#define MITTY_HUB_SRC_BLE_LINUX_H_

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#include "att_client.h"
#include "bud_frame.h"
#include "bud_session.h"

namespace mitty {
namespace ble {

// Parses "AA:BB:CC:DD:EE:FF" into the byte order Linux uses (reversed).
bool ParseAddress(const std::string& text, std::array<uint8_t, 6>* out);

struct LinkOptions {
  std::string address;          // the bud's Bluetooth address
  bool random_address = false;  // true for a random (not public) address
  int connect_timeout_ms = 10000;
  int retry_ms = 3000;
};

class BleLink : public FrameLink {
 public:
  BleLink(LinkOptions options, BudSession* session);
  ~BleLink() override;

  // Starts connecting in the background, and reconnects whenever the link
  // drops. Returns false with `error` set if BLE can't work on this computer.
  bool Start(std::string* error);
  void Stop();

  // FrameLink.
  bool SendFrame(const bud::Frame& frame) override;

 private:
  void Run();
  // Returns a connected socket, or -1 with `error` set.
  int Connect(std::string* error);
  void Wait(int ms);

  const LinkOptions options_;
  BudSession* const session_;
  std::array<uint8_t, 6> address_{};

  std::atomic<bool> stop_{false};
  std::thread thread_;
  std::mutex mu_;
  std::condition_variable cv_;
  AttClient* client_ = nullptr;  // guarded by mu_
};

}  // namespace ble
}  // namespace mitty

#endif  // MITTY_HUB_SRC_BLE_LINUX_H_
