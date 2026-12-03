// Speaks the bud message protocol with one real bud over a frame link, such
// as BLE. It turns the bud's frames into Hub calls, and the hub's output
// requests into COMMAND frames. See shared/ble_transport.md.
#ifndef MITTY_HUB_SRC_BUD_SESSION_H_
#define MITTY_HUB_SRC_BUD_SESSION_H_

#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "bud_frame.h"
#include "hub.hpp"

namespace mitty {

// Carries whole frames to the bud.
class FrameLink {
 public:
  virtual ~FrameLink() = default;
  // Sends one frame. Returns false if the link is down. The session calls this
  // from the hub's main loop.
  virtual bool SendFrame(const bud::Frame& frame) = 0;
};

struct BudSessionConfig {
  std::string bud_id = "windowsill";
  std::vector<uint8_t> key;
  // DESCRIBE component type ID -> hub part ID, as in buds/demo_bud.
  std::map<uint16_t, std::string> part_by_type = {{0x0001, "fern-soil"},
                                                  {0x0002, "plant-pump"}};
  // How long to wait for an ACK before sending a COMMAND again.
  int64_t resend_interval_ms = 1000;
};

class BudSession : public BudTransport {
 public:
  // `first_counter` is the hub's first frame counter. Start it from the clock
  // so it keeps rising across hub restarts.
  BudSession(BudSessionConfig config, uint32_t first_counter);

  // Set once, before the link starts.
  void SetLink(FrameLink* link) { link_ = link; }

  // Link events. Safe to call from any thread. They are handled in Step().
  void OnConnected();
  void OnDisconnected();
  void OnFrame(bud::Frame frame);

  // BudTransport. The hub calls this with its lock held, so it only queues.
  void sendOutput(const OutputRequest& request) override;

  // Handles queued events, sends commands, and resends commands without an
  // ACK. Call this from the hub's main loop.
  void Step(Hub& hub, int64_t now_ms);

  struct Stats {
    int frames_in = 0;
    int frames_out = 0;
    int bad_tags = 0;
    int refusals_sent = 0;
    int resends = 0;
  };
  // Only call this from the thread that calls Step().
  const Stats& stats() const { return stats_; }

 private:
  struct Event {
    enum Kind { kConnected, kDisconnected, kFrame } kind;
    bud::Frame frame;
  };

  // A COMMAND sent to the bud that the hub is still waiting on.
  struct Outstanding {
    uint32_t counter = 0;
    std::string command_id;
    bool on = false;
    uint16_t duration_s = 0;
    int64_t expires_at_ms = 0;
    int64_t last_sent_ms = 0;
    bool acked = false;
  };

  void HandleFrame(Hub& hub, const bud::Frame& frame);
  void HandleHello(Hub& hub, const bud::Message& m);
  void HandleDescribe(const bud::Message& m);
  void HandleReading(Hub& hub, const bud::Message& m);
  void HandleApplied(Hub& hub, const bud::Message& m);
  void HandleAck(const bud::Message& m);
  void HandleRefuse(Hub& hub, const bud::Message& m);
  void StartCommand(const OutputRequest& request, int64_t now_ms);
  void ResendDue(int64_t now_ms);
  void SendCommand(uint16_t component, const Outstanding& out, bool retransmit);
  void SendAck(uint32_t ref_counter);
  void SendRefuse(uint32_t ref_counter, bud::RefuseReason reason);
  void SendSync();
  void Send(bud::Message m);
  // The hub part for a component, or "" if the bud never described it or its
  // type has no part.
  std::string PartFor(uint16_t component) const;

  const BudSessionConfig config_;
  const bud::FrameCodec codec_;
  FrameLink* link_ = nullptr;

  std::mutex mu_;  // guards events_ and requests_
  std::deque<Event> events_;
  std::deque<OutputRequest> requests_;

  // Everything below is only touched in Step().
  bool connected_ = false;
  bool online_ = false;
  bool synced_ = false;
  bool have_bud_counter_ = false;
  uint32_t bud_counter_ = 0;
  uint32_t next_counter_;
  std::map<uint16_t, uint16_t> type_by_component_;
  std::map<std::string, uint16_t> component_by_part_;
  std::map<uint16_t, Outstanding> outstanding_;  // by component
  Stats stats_;
};

}  // namespace mitty

#endif  // MITTY_HUB_SRC_BUD_SESSION_H_
