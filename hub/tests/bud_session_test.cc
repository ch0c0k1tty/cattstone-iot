// Tests the bud session with a fake link and a fake bud.
#include "bud_session.h"

#include <string>
#include <vector>

#include "bud_frame.h"
#include "check.h"
#include "hub.hpp"

namespace {

namespace bud = mitty::bud;
using mitty::BudSession;
using mitty::BudSessionConfig;
using mitty::CommandInput;
using mitty::CommandResult;
using mitty::Hub;
using mitty::Part;

const std::vector<uint8_t> kKey = {1, 2,  3,  4,  5,  6,  7,  8,
                                   9, 10, 11, 12, 13, 14, 15, 16};
// The demo bud's components. It has no tank sensor.
constexpr uint16_t kSoil = 4;
constexpr uint16_t kPump = 5;

class ManualClock : public mitty::Clock {
 public:
  int64_t nowMs() const override { return now_ms; }
  int64_t now_ms = 1800000000000LL;
};

class FakeLink : public mitty::FrameLink {
 public:
  bool SendFrame(const bud::Frame& frame) override {
    sent.push_back(frame);
    return up;
  }
  std::vector<bud::Frame> sent;
  bool up = true;
};

// A hub, a session, and a fake bud that writes frames to the session.
class Rig {
 public:
  Rig()
      : session_(Config(), 5000),
        hub(clock, session_, Watering()),
        codec(kKey) {
    session_.SetLink(&link);
    hub.loadDemoHousehold();
  }

  // The demo bud has no tank sensor, so the hub fakes the tank level.
  static mitty::WateringConfig Watering() {
    mitty::WateringConfig w;
    w.demoFixedTank = true;
    return w;
  }

  static BudSessionConfig Config() {
    BudSessionConfig c;
    c.key = kKey;
    return c;
  }

  void Step() { session_.Step(hub, clock.now_ms); }
  void Advance(int64_t ms) { clock.now_ms += ms; }

  // Sends a frame from the bud and steps the session. Returns the frames the
  // hub sent back.
  std::vector<bud::Message> FromBud(bud::Message m) {
    if (m.counter == 0) m.counter = ++bud_counter;
    return Raw(codec.Encode(m));
  }

  std::vector<bud::Message> Raw(const bud::Frame& frame) {
    session_.OnFrame(frame);
    return Replies();
  }

  std::vector<bud::Message> Replies() {
    const size_t before = link.sent.size();
    Step();
    std::vector<bud::Message> out;
    for (size_t i = before; i < link.sent.size(); ++i) {
      const bud::DecodeResult r = codec.Decode(link.sent[i]);
      CHECK(r.status == bud::DecodeStatus::kOk);
      CHECK(r.message.flags & bud::kFromHub);
      out.push_back(r.message);
    }
    return out;
  }

  static bud::Message Hello() {
    bud::Message m;
    m.type = bud::MessageType::kHello;
    m.flags = bud::kAckRequired;
    m.socket_count = 2;
    return m;
  }

  static bud::Message Describe(uint16_t component, uint16_t type) {
    bud::Message m;
    m.type = bud::MessageType::kDescribe;
    m.flags = bud::kAckRequired;
    m.component = component;
    m.component_type = type;
    return m;
  }

  static bud::Message Reading(uint16_t component, int32_t thousandths) {
    bud::Message m;
    m.type = bud::MessageType::kReading;
    m.component = component;
    m.member = 1;
    m.value = bud::Value{bud::ValueType::kScaled, thousandths};
    return m;
  }

  static bud::Message Applied(bool on) {
    bud::Message m;
    m.type = bud::MessageType::kApplied;
    m.flags = bud::kAckRequired;
    m.component = kPump;
    m.member = 1;
    m.value = bud::Value{bud::ValueType::kBool, on ? 1 : 0};
    return m;
  }

  static bud::Message Ack(uint32_t ref) {
    bud::Message m;
    m.type = bud::MessageType::kAck;
    m.ref_counter = ref;
    return m;
  }

  // Connects and runs the start-up exchange from shared/ble_transport.md.
  void Connect(double soil = 50) {
    session_.OnConnected();
    Step();
    FromBud(Hello());
    FromBud(Describe(kSoil, 0x0001));
    FromBud(Describe(kPump, 0x0002));
    FromBud(Applied(false));
    FromBud(Reading(kSoil, static_cast<int32_t>(soil * 1000)));
  }

  void Disconnect() {
    session_.OnDisconnected();
    Step();
  }

  // Asks the hub to run the pump and returns the COMMAND frame it sent.
  CommandResult PumpOn(bud::Message* command) {
    CommandInput in;
    in.state = "on";
    in.durationSeconds = 10;
    in.expiresAtMs = clock.now_ms + 15000;
    CommandResult c = hub.submitCommand("plant-pump", in);
    std::vector<bud::Message> sent = Replies();
    CHECK(sent.size() == 1);
    if (!sent.empty()) *command = sent[0];
    return c;
  }

  Part GetPart(const std::string& id) {
    for (const Part& p : hub.snapshot().parts) {
      if (p.id == id) return p;
    }
    return Part();
  }

  bool BudOnline() {
    for (const auto& b : hub.snapshot().buds) {
      if (b.id == "windowsill") return b.online;
    }
    return false;
  }

  bool ActivityMentions(const std::string& text) {
    for (const auto& e : hub.activity(500)) {
      if (e.message.find(text) != std::string::npos) return true;
    }
    return false;
  }

  ManualClock clock;
  FakeLink link;

 private:
  BudSession session_;

 public:
  Hub hub;
  bud::FrameCodec codec;
  uint32_t bud_counter = 0;
};

bool IsAckOf(const bud::Message& m, uint32_t counter) {
  return m.type == bud::MessageType::kAck && m.ref_counter == counter;
}

bool IsRefuse(const bud::Message& m, bud::RefuseReason reason) {
  return m.type == bud::MessageType::kRefuse &&
         m.reason == static_cast<uint8_t>(reason);
}

}  // namespace

int main() {
  mitty_check::Run("frames before a connection are ignored", [] {
    Rig r;
    CHECK(r.FromBud(Rig::Hello()).empty());
    CHECK(!r.BudOnline());
  });

  mitty_check::Run("start-up exchange ACKs, syncs, and fills in parts", [] {
    Rig r;
    r.link.sent.clear();
    r.Connect(42.5);
    std::vector<bud::Message> all;
    for (const bud::Frame& f : r.link.sent)
      all.push_back(r.codec.Decode(f).message);
    // ACK(hello), ACK(describe soil), SYNC, ACK(describe pump), ACK(applied).
    CHECK(all.size() == 5);
    CHECK(IsAckOf(all[0], 1));
    CHECK(IsAckOf(all[1], 2));
    CHECK(all[2].type == bud::MessageType::kSync);
    CHECK(all[2].sync.empty());
    CHECK(IsAckOf(all[4], 4));
    for (size_t i = 1; i < all.size(); ++i)
      CHECK(all[i].counter > all[i - 1].counter);

    CHECK(r.BudOnline());
    CHECK(r.GetPart("fern-soil").everReported);
    CHECK(r.GetPart("fern-soil").value == 42.5);
    CHECK(r.GetPart("tank").value == 50);  // the demo value
    CHECK(r.GetPart("plant-pump").reported == std::string("off"));
  });

  mitty_check::Run("a pump command is sent, ACKed, and confirmed", [] {
    Rig r;
    r.Connect();
    bud::Message cmd;
    CommandResult c = r.PumpOn(&cmd);
    CHECK(c.ok);
    CHECK(cmd.type == bud::MessageType::kCommand);
    CHECK(cmd.component == kPump);
    CHECK(cmd.member == 1);
    CHECK(cmd.value.type == bud::ValueType::kBool && cmd.value.number == 1);
    CHECK(cmd.duration_s == 10);  // the bud's timer ends the run
    CHECK(cmd.flags & bud::kAckRequired);
    CHECK(!(cmd.flags & bud::kRetransmit));

    CHECK(r.FromBud(Rig::Ack(cmd.counter)).empty());
    CHECK(r.hub.getCommand(c.command.id)->status == "pending");
    r.FromBud(Rig::Applied(true));
    CHECK(r.hub.getCommand(c.command.id)->status == "applied");
    CHECK(r.GetPart("plant-pump").reported == std::string("on"));
  });

  mitty_check::Run("a command without an ACK is resent until it expires", [] {
    Rig r;
    r.Connect();
    bud::Message cmd;
    r.PumpOn(&cmd);
    r.Advance(500);
    CHECK(r.Replies().empty());
    r.Advance(600);
    std::vector<bud::Message> again = r.Replies();
    CHECK(again.size() == 1);
    if (!again.empty()) {
      CHECK(again[0].counter == cmd.counter);
      CHECK(again[0].flags & bud::kRetransmit);
    }
    int resends = 0;
    for (int i = 0; i < 20; ++i) {
      r.Advance(1000);
      resends += static_cast<int>(r.Replies().size());
    }
    CHECK(resends == 13);  // the command expires 15 s after it was made
  });

  mitty_check::Run("an ACK stops resends", [] {
    Rig r;
    r.Connect();
    bud::Message cmd;
    r.PumpOn(&cmd);
    r.FromBud(Rig::Ack(cmd.counter));
    r.Advance(5000);
    CHECK(r.Replies().empty());
  });

  mitty_check::Run("a matching APPLIED confirms a command with a lost ACK", [] {
    Rig r;
    r.Connect();
    bud::Message cmd;
    CommandResult c = r.PumpOn(&cmd);
    r.FromBud(Rig::Applied(true));
    CHECK(r.hub.getCommand(c.command.id)->status == "applied");
    r.Advance(3000);
    CHECK(r.Replies().empty());  // no resends once confirmed
  });

  mitty_check::Run("a different APPLIED before the ACK is the bud's own", [] {
    Rig r;
    r.Connect();
    bud::Message cmd;
    CommandResult c = r.PumpOn(&cmd);
    r.FromBud(Rig::Applied(false));
    CHECK(r.hub.getCommand(c.command.id)->status == "pending");
  });

  mitty_check::Run("a REFUSE fails the command", [] {
    Rig r;
    r.Connect();
    bud::Message cmd;
    CommandResult c = r.PumpOn(&cmd);
    bud::Message refuse;
    refuse.type = bud::MessageType::kRefuse;
    refuse.ref_counter = cmd.counter;
    refuse.reason =
        static_cast<uint8_t>(bud::RefuseReason::kBlockedBySafeguard);
    r.FromBud(refuse);
    CHECK(r.hub.getCommand(c.command.id)->status == "failed");
    CHECK(r.hub.getCommand(c.command.id)->reason ==
          "bud_refused_blocked_by_safeguard");
    CHECK(!r.GetPart("plant-pump").pending);
    r.Advance(3000);
    CHECK(r.Replies().empty());  // no resends after a refusal
  });

  mitty_check::Run("the bud's own stop is reported as a safe stop", [] {
    Rig r;
    r.Connect();
    bud::Message cmd;
    r.PumpOn(&cmd);
    r.FromBud(Rig::Ack(cmd.counter));
    r.FromBud(Rig::Applied(true));
    r.FromBud(Rig::Applied(false));
    CHECK(r.GetPart("plant-pump").reported == std::string("off"));
    CHECK(r.ActivityMentions("turned off on its own"));
  });

  mitty_check::Run("disconnect takes the bud offline and fails commands", [] {
    Rig r;
    r.Connect();
    bud::Message cmd;
    CommandResult c = r.PumpOn(&cmd);
    r.Disconnect();
    CHECK(!r.BudOnline());
    CHECK(r.hub.getCommand(c.command.id)->status == "failed");
    r.Advance(3000);
    CHECK(r.Replies().empty());
  });

  mitty_check::Run("a reconnect accepts a bud that restarted its counter", [] {
    Rig r;
    r.Connect();
    r.Disconnect();
    r.bud_counter = 0;
    r.Connect();
    CHECK(r.BudOnline());
    CHECK(r.GetPart("plant-pump").reported == std::string("off"));
  });

  mitty_check::Run("counter rules: duplicate, outdated, stale reply", [] {
    Rig r;
    r.Connect();
    bud::Message reading = Rig::Reading(kSoil, 40000);
    reading.flags = bud::kAckRequired;
    reading.counter = 100;
    std::vector<bud::Message> out = r.FromBud(reading);
    CHECK(out.size() == 1 && IsAckOf(out[0], 100));
    out = r.FromBud(reading);  // same counter: ACK again
    CHECK(out.size() == 1 && IsAckOf(out[0], 100));
    reading.counter = 99;
    out = r.FromBud(reading);
    CHECK(out.size() == 1 &&
          IsRefuse(out[0], bud::RefuseReason::kDuplicateOrOutdated));
    bud::Message ack = Rig::Ack(1);
    ack.counter = 50;
    CHECK(r.FromBud(ack).empty());  // stale reply, dropped
  });

  mitty_check::Run("bad frames get the right answer", [] {
    Rig r;
    r.Connect();
    bud::Frame bad = r.codec.Encode(Rig::Reading(kSoil, 1000));
    bad[2] ^= 0x80;  // breaks the tag
    CHECK(r.Raw(bad).empty());

    bad = r.codec.Encode(Rig::Reading(kSoil, 1000));
    bad.pop_back();
    std::vector<bud::Message> out = r.Raw(bad);
    CHECK(out.size() == 1 && IsRefuse(out[0], bud::RefuseReason::kMalformed));

    bud::Message m = Rig::Applied(true);
    m.counter = 200;
    m.value.number = 5;
    out = r.Raw(r.codec.Encode(m));
    CHECK(out.size() == 1 &&
          IsRefuse(out[0], bud::RefuseReason::kValueOutOfRange));

    m = Rig::Hello();
    m.version = 9;
    m.counter = 201;
    out = r.Raw(r.codec.Encode(m));
    CHECK(out.size() == 1 &&
          IsRefuse(out[0], bud::RefuseReason::kUnsupportedVersion));
    CHECK(out.size() == 1 && out[0].ref_counter == 201);

    m = Rig::Reading(99, 1000);  // never described
    m.counter = 202;
    out = r.FromBud(m);
    CHECK(out.size() == 1 &&
          IsRefuse(out[0], bud::RefuseReason::kUnknownComponentOrMember));

    m = Rig::Reading(kSoil, 1000);
    m.counter = 203;
    m.flags = bud::kFromHub;  // a hub frame echoed back
    CHECK(r.FromBud(m).empty());
  });

  mitty_check::Run("an unknown reading changes nothing", [] {
    Rig r;
    r.Connect(42);
    bud::Message m = Rig::Reading(kSoil, 0);
    m.value = bud::Value();
    m.flags = bud::kAckRequired;
    std::vector<bud::Message> out = r.FromBud(m);
    CHECK(out.size() == 1 && out[0].type == bud::MessageType::kAck);
    CHECK(r.GetPart("fern-soil").value == 42);
  });

  return mitty_check::Finish();
}
