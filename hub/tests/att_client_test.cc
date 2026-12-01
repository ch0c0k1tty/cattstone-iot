// Tests the ATT client against a fake bud GATT server over a socket pair.
#include "att_client.h"

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ble_linux.h"
#include "check.h"

namespace {

namespace ble = mitty::ble;
using Bytes = std::vector<uint8_t>;

constexpr uint16_t kServiceStart = 0x0010;
constexpr uint16_t kServiceEnd = 0x0018;
constexpr uint16_t kToBudValue = 0x0012;
constexpr uint16_t kFromBudValue = 0x0014;
constexpr uint16_t kCccd = 0x0015;

void Put16(Bytes* b, uint16_t x) {
  b->push_back(static_cast<uint8_t>(x));
  b->push_back(static_cast<uint8_t>(x >> 8));
}

uint16_t Get16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

struct ServerOptions {
  uint16_t mtu = 185;
  uint8_t to_bud_props = 0x0C;  // write without response, write
  bool has_service = true;
  bool asks_mtu_first = false;
  bool one_characteristic_per_response = false;
  int write_response_delay_ms = 0;
};

// A bud's GATT server: the Mitty service with To bud, From bud, its CCCD,
// and one unrelated characteristic.
class FakeBud {
 public:
  FakeBud(int fd, ServerOptions options) : fd_(fd), options_(options) {
    thread_ = std::thread([this] { Run(); });
  }
  ~FakeBud() {
    stop_ = true;
    thread_.join();
  }

  void Send(const Bytes& pdu) { send(fd_, pdu.data(), pdu.size(), 0); }

  void Notify(uint16_t handle, const Bytes& value, uint8_t opcode = 0x1B) {
    Bytes pdu = {opcode};
    Put16(&pdu, handle);
    pdu.insert(pdu.end(), value.begin(), value.end());
    Send(pdu);
  }

  std::vector<Bytes> Received() {
    std::lock_guard<std::mutex> lock(mu_);
    return received_;
  }

  // Values written to To bud, in order.
  std::vector<Bytes> Writes(uint8_t* opcode = nullptr) {
    std::vector<Bytes> out;
    for (const Bytes& p : Received()) {
      if ((p[0] == 0x52 || p[0] == 0x12) && Get16(&p[1]) == kToBudValue) {
        if (opcode) *opcode = p[0];
        out.emplace_back(p.begin() + 3, p.end());
      }
    }
    return out;
  }

  std::atomic<bool> notifying{false};
  std::atomic<int> most_in_flight{0};

 private:
  void Run() {
    if (options_.asks_mtu_first) {
      Bytes req = {0x02};
      Put16(&req, 100);
      Send(req);
      Send({0x0A, 0x01, 0x00});  // a Read Request the hub must refuse
    }
    int in_flight = 0;
    std::vector<int64_t> due;
    while (!stop_) {
      pollfd p{fd_, POLLIN, 0};
      if (poll(&p, 1, 5) > 0 && (p.revents & POLLIN)) {
        uint8_t buf[600];
        const ssize_t n = recv(fd_, buf, sizeof(buf), 0);
        if (n <= 0) return;
        Bytes pdu(buf, buf + n);
        {
          std::lock_guard<std::mutex> lock(mu_);
          received_.push_back(pdu);
        }
        if (pdu[0] == 0x12 && Get16(&pdu[1]) == kToBudValue) {
          ++in_flight;
          if (in_flight > most_in_flight) most_in_flight = in_flight;
          due.push_back(Now() + options_.write_response_delay_ms);
        } else {
          Answer(pdu);
        }
      }
      while (!due.empty() && Now() >= due.front()) {
        due.erase(due.begin());
        --in_flight;
        Send({0x13});
      }
    }
  }

  static int64_t Now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
  }

  void Error(uint8_t opcode, uint16_t handle, uint8_t code) {
    Bytes rsp = {0x01, opcode};
    Put16(&rsp, handle);
    rsp.push_back(code);
    Send(rsp);
  }

  void Characteristic(Bytes* rsp, uint16_t decl, uint8_t props, uint16_t value,
                      const ble::Uuid128& uuid) {
    Put16(rsp, decl);
    rsp->push_back(props);
    Put16(rsp, value);
    rsp->insert(rsp->end(), uuid.begin(), uuid.end());
  }

  void Answer(const Bytes& pdu) {
    switch (pdu[0]) {
      case 0x02: {  // Exchange MTU
        Bytes rsp = {0x03};
        Put16(&rsp, options_.mtu);
        Send(rsp);
        return;
      }
      case 0x06: {  // Find By Type Value
        const ble::Uuid128 want = ble::BudServiceUuid();
        if (!options_.has_service ||
            !std::equal(want.begin(), want.end(), pdu.begin() + 7)) {
          Error(0x06, 0x0001, 0x0A);
          return;
        }
        Bytes rsp = {0x07};
        Put16(&rsp, kServiceStart);
        Put16(&rsp, kServiceEnd);
        Send(rsp);
        return;
      }
      case 0x08: {  // Read By Type, characteristics
        const uint16_t start = Get16(&pdu[1]);
        Bytes rsp = {0x09, 21};
        if (start <= 0x0011) {
          Characteristic(&rsp, 0x0011, options_.to_bud_props, kToBudValue,
                         ble::ToBudUuid());
        }
        if (start <= 0x0013 &&
            (rsp.size() == 2 || !options_.one_characteristic_per_response)) {
          Characteristic(&rsp, 0x0013, 0x10, kFromBudValue, ble::FromBudUuid());
        }
        if (rsp.size() == 2 && start <= 0x0016) {
          rsp = {0x09, 7};  // a 16-bit UUID characteristic
          Put16(&rsp, 0x0016);
          rsp.push_back(0x02);
          Put16(&rsp, 0x0017);
          Put16(&rsp, 0x2A00);
        }
        if (rsp.size() == 2) {
          Error(0x08, start, 0x0A);
          return;
        }
        Send(rsp);
        return;
      }
      case 0x04: {  // Find Information
        const uint16_t start = Get16(&pdu[1]);
        if (start > kCccd) {
          Error(0x04, start, 0x0A);
          return;
        }
        Bytes rsp = {0x05, 1};
        Put16(&rsp, kCccd);
        Put16(&rsp, 0x2902);
        Send(rsp);
        return;
      }
      case 0x12:  // Write Request, the CCCD
        if (Get16(&pdu[1]) == kCccd && pdu.size() == 5) {
          notifying = Get16(&pdu[3]) == 0x0001;
          Send({0x13});
        } else {
          Error(0x12, Get16(&pdu[1]), 0x03);
        }
        return;
      default:
        return;
    }
  }

  const int fd_;
  const ServerOptions options_;
  std::atomic<bool> stop_{false};
  std::thread thread_;
  std::mutex mu_;
  std::vector<Bytes> received_;
};

struct Pair {
  Pair() {
    if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, fds) != 0) {
      socketpair(AF_UNIX, SOCK_DGRAM, 0, fds);
    }
  }
  ~Pair() {
    close(fds[0]);
    if (fds[1] >= 0) close(fds[1]);
  }
  int fds[2] = {-1, -1};
};

const ble::AttClient::FrameHandler kIgnore = [](const uint8_t*, size_t) {};

// Pumps until `done` is true or a second passes.
template <typename F>
bool PumpUntil(ble::AttClient* att, F done,
               const ble::AttClient::FrameHandler& on_frame = kIgnore) {
  for (int i = 0; i < 100 && !done(); ++i) {
    if (!att->Pump(10, on_frame)) return false;
  }
  return done();
}

}  // namespace

int main() {
  mitty_check::Run("parses UUIDs and addresses", [] {
    ble::Uuid128 u{};
    CHECK(ble::ParseUuid("a6810001-2b2c-4b1c-85ab-b4459cc0f550", &u));
    CHECK(u[15] == 0xA6 && u[14] == 0x81 && u[12] == 0x01 && u[0] == 0x50);
    CHECK(!ble::ParseUuid("a6810001-2b2c", &u));
    std::array<uint8_t, 6> a{};
    CHECK(ble::ParseAddress("AA:bb:CC:01:02:03", &a));
    CHECK(a[0] == 0x03 && a[5] == 0xAA);
    CHECK(!ble::ParseAddress("AA-BB-CC-01-02-03", &a));
    CHECK(!ble::ParseAddress("AA:BB:CC", &a));
  });

  mitty_check::Run("sets up and writes frames without response", [] {
    Pair pair;
    FakeBud bud(pair.fds[1], ServerOptions());
    ble::AttClient att(pair.fds[0]);
    CHECK(att.Setup(2000, kIgnore) == "");
    CHECK(att.mtu() == 185);
    CHECK(att.uses_write_without_response());
    CHECK(bud.notifying);

    att.Enqueue({1, 2, 3});
    att.Enqueue({4, 5});
    uint8_t opcode = 0;
    CHECK(PumpUntil(&att, [&] { return bud.Writes(&opcode).size() == 2; }));
    CHECK(opcode == 0x52);
    CHECK((bud.Writes()[0] == Bytes{1, 2, 3}));
    CHECK((bud.Writes()[1] == Bytes{4, 5}));
  });

  mitty_check::Run("passes notifications and confirms indications", [] {
    Pair pair;
    FakeBud bud(pair.fds[1], ServerOptions());
    ble::AttClient att(pair.fds[0]);
    CHECK(att.Setup(2000, kIgnore) == "");
    std::vector<Bytes> frames;
    auto collect = [&](const uint8_t* d, size_t n) {
      frames.emplace_back(d, d + n);
    };
    bud.Notify(kFromBudValue, {9, 8, 7});
    bud.Notify(0x0017, {1});  // a different characteristic
    bud.Notify(kFromBudValue, {6}, 0x1D);
    CHECK(PumpUntil(&att, [&] { return frames.size() == 2; }, collect));
    CHECK((frames[0] == Bytes{9, 8, 7}));
    CHECK((frames[1] == Bytes{6}));
    bool confirmed = false;
    PumpUntil(&att, [&] {
      for (const Bytes& p : bud.Received()) confirmed |= p[0] == 0x1E;
      return confirmed;
    });
    CHECK(confirmed);
  });

  mitty_check::Run("uses one write request at a time when it must", [] {
    Pair pair;
    ServerOptions o;
    o.to_bud_props = 0x08;
    o.write_response_delay_ms = 30;
    FakeBud bud(pair.fds[1], o);
    ble::AttClient att(pair.fds[0]);
    CHECK(att.Setup(2000, kIgnore) == "");
    CHECK(!att.uses_write_without_response());
    for (uint8_t i = 0; i < 4; ++i) att.Enqueue({i});
    uint8_t opcode = 0;
    CHECK(PumpUntil(&att, [&] { return bud.Writes(&opcode).size() == 4; }));
    CHECK(opcode == 0x12);
    CHECK(bud.most_in_flight == 1);
    CHECK((bud.Writes()[3] == Bytes{3}));
  });

  mitty_check::Run("handles a bud that asks first and splits lists", [] {
    Pair pair;
    ServerOptions o;
    o.asks_mtu_first = true;
    o.one_characteristic_per_response = true;
    FakeBud bud(pair.fds[1], o);
    ble::AttClient att(pair.fds[0]);
    CHECK(att.Setup(2000, kIgnore) == "");
    CHECK(att.mtu() == 100);
    bool mtu_answered = false, read_refused = false;
    for (const Bytes& p : bud.Received()) {
      mtu_answered |= p[0] == 0x03;
      read_refused |= p[0] == 0x01 && p.size() == 5 && p[1] == 0x0A;
    }
    CHECK(mtu_answered);
    CHECK(read_refused);
  });

  mitty_check::Run("explains a small MTU", [] {
    Pair pair;
    ServerOptions o;
    o.mtu = 23;
    FakeBud bud(pair.fds[1], o);
    ble::AttClient att(pair.fds[0]);
    const std::string error = att.Setup(2000, kIgnore);
    CHECK(error.find("setMTU(247)") != std::string::npos);
  });

  mitty_check::Run("explains a missing service", [] {
    Pair pair;
    ServerOptions o;
    o.has_service = false;
    FakeBud bud(pair.fds[1], o);
    ble::AttClient att(pair.fds[0]);
    CHECK(att.Setup(2000, kIgnore) == "the bud has no Mitty bud service");
  });

  mitty_check::Run("times out on a silent bud and notices a closed link", [] {
    Pair pair;
    ble::AttClient att(pair.fds[0]);
    CHECK(att.Setup(100, kIgnore) ==
          "MTU exchange failed: the bud did not answer in time");
    close(pair.fds[1]);
    pair.fds[1] = -1;
    CHECK(!att.Pump(100, kIgnore));
  });

  return mitty_check::Finish();
}
