#include "ble_linux.h"

#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <iostream>
#include <utility>

#ifdef __linux__
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#endif

namespace mitty {
namespace ble {
namespace {

#ifdef __linux__
// From the Linux Bluetooth headers, so libbluetooth-dev isn't needed.
constexpr int kAfBluetooth = 31;
constexpr int kBtProtoL2cap = 0;
constexpr uint16_t kAttCid = 4;
constexpr uint8_t kAddressLePublic = 1;
constexpr uint8_t kAddressLeRandom = 2;
constexpr int kSolBluetooth = 274;
constexpr int kBtSecurity = 4;
constexpr uint8_t kBtSecurityMedium = 2;  // encrypted, Just Works pairing

struct BtSecurity {
  uint8_t level;
  uint8_t key_size;
};

struct SockaddrL2 {
  sa_family_t l2_family;
  uint16_t l2_psm;
  uint8_t l2_bdaddr[6];
  uint16_t l2_cid;
  uint8_t l2_bdaddr_type;
};
#endif

int HexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace

bool ParseAddress(const std::string& text, std::array<uint8_t, 6>* out) {
  if (text.size() != 17) return false;
  for (int i = 0; i < 6; ++i) {
    const int hi = HexValue(text[i * 3]);
    const int lo = HexValue(text[i * 3 + 1]);
    if (hi < 0 || lo < 0) return false;
    if (i < 5 && text[i * 3 + 2] != ':') return false;
    (*out)[5 - i] = static_cast<uint8_t>(hi * 16 + lo);
  }
  return true;
}

BleLink::BleLink(LinkOptions options, BudSession* session)
    : options_(std::move(options)), session_(session) {}

BleLink::~BleLink() { Stop(); }

bool BleLink::Start(std::string* error) {
#ifndef __linux__
  *error = "BLE needs Linux, such as a Raspberry Pi. Run with --sim here.";
  return false;
#else
  if (!ParseAddress(options_.address, &address_)) {
    *error = "Bluetooth address must look like AA:BB:CC:DD:EE:FF.";
    return false;
  }
  const int probe = socket(kAfBluetooth, SOCK_SEQPACKET, kBtProtoL2cap);
  if (probe < 0) {
    *error = std::string("Could not open a Bluetooth socket: ") +
             std::strerror(errno) +
             ". Check that this computer has Bluetooth and that it's on.";
    return false;
  }
  close(probe);
  thread_ = std::thread([this] { Run(); });
  return true;
#endif
}

void BleLink::Stop() {
  stop_ = true;
  {
    std::lock_guard<std::mutex> lock(mu_);
    if (client_) client_->Wake();
  }
  cv_.notify_all();
  if (thread_.joinable()) thread_.join();
}

bool BleLink::SendFrame(const bud::Frame& frame) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!client_) return false;
  client_->Enqueue(frame);
  return true;
}

void BleLink::Wait(int ms) {
  std::unique_lock<std::mutex> lock(mu_);
  cv_.wait_for(lock, std::chrono::milliseconds(ms),
               [this] { return stop_.load(); });
}

int BleLink::Connect(std::string* error) {
#ifndef __linux__
  *error = "BLE needs Linux";
  return -1;
#else
  const int fd = socket(kAfBluetooth, SOCK_SEQPACKET, kBtProtoL2cap);
  if (fd < 0) {
    *error = std::string("socket: ") + std::strerror(errno);
    return -1;
  }
  SockaddrL2 local{};
  local.l2_family = kAfBluetooth;
  local.l2_cid = kAttCid;  // Bluetooth is little-endian, like the Pi
  local.l2_bdaddr_type = kAddressLePublic;
  if (bind(fd, reinterpret_cast<sockaddr*>(&local), sizeof(local)) < 0) {
    *error = std::string("bind: ") + std::strerror(errno);
    close(fd);
    return -1;
  }

  // The bud only talks over an encrypted link. The kernel pairs with it
  // (Just Works) or uses the stored bond before connect() completes.
  const BtSecurity security{kBtSecurityMedium, 0};
  if (setsockopt(fd, kSolBluetooth, kBtSecurity, &security,
                 sizeof(security)) < 0) {
    *error = std::string("setsockopt(BT_SECURITY): ") + std::strerror(errno);
    close(fd);
    return -1;
  }

  SockaddrL2 remote{};
  remote.l2_family = kAfBluetooth;
  remote.l2_cid = kAttCid;
  std::memcpy(remote.l2_bdaddr, address_.data(), 6);
  remote.l2_bdaddr_type =
      options_.random_address ? kAddressLeRandom : kAddressLePublic;

  const int flags = fcntl(fd, F_GETFL);
  fcntl(fd, F_SETFL, flags | O_NONBLOCK);
  if (connect(fd, reinterpret_cast<sockaddr*>(&remote), sizeof(remote)) < 0 &&
      errno != EINPROGRESS) {
    *error = std::string("connect: ") + std::strerror(errno);
    close(fd);
    return -1;
  }
  // Wait in short slices so Stop() isn't held up.
  int waited = 0;
  for (;;) {
    pollfd p{fd, POLLOUT, 0};
    const int ready = poll(&p, 1, 200);
    if (ready > 0) break;
    waited += 200;
    if (stop_ || waited >= options_.connect_timeout_ms) {
      *error = stop_ ? "stopped"
                     : "the bud did not answer (is it on and advertising?)";
      close(fd);
      return -1;
    }
  }
  int so_error = 0;
  socklen_t len = sizeof(so_error);
  getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_error, &len);
  if (so_error != 0) {
    *error = std::string("connect: ") + std::strerror(so_error);
    close(fd);
    return -1;
  }
  fcntl(fd, F_SETFL, flags);
  return fd;
#endif
}

void BleLink::Run() {
  std::string last_error;
  auto on_frame = [this](const uint8_t* data, size_t size) {
    session_->OnFrame(bud::Frame(data, data + size));
  };
  while (!stop_) {
    std::string error;
    const int fd = Connect(&error);
    if (fd < 0) {
      if (error != last_error && !stop_) {
        std::cerr << "BLE: can't connect to " << options_.address << ": "
                  << error << ". Retrying." << std::endl;
        last_error = error;
      }
      Wait(options_.retry_ms);
      continue;
    }
    bool ready = false;
    {
      AttClient att(fd);
      // Tell the session first, so frames that arrive during setup count.
      // Frames the session sends wait in the outbox until setup is done.
      {
        std::lock_guard<std::mutex> lock(mu_);
        client_ = &att;
      }
      session_->OnConnected();
      error = att.Setup(options_.connect_timeout_ms, on_frame);
      ready = error.empty();
      if (!ready) {
        if (error != last_error) {
          std::cerr << "BLE: connected to " << options_.address
                    << ", but setup failed: " << error << std::endl;
          last_error = error;
        }
      } else {
        last_error.clear();
        std::cout << "BLE: connected to " << options_.address << " (MTU "
                  << att.mtu() << ", "
                  << (att.uses_write_without_response()
                          ? "write without response"
                          : "write with response")
                  << ")" << std::endl;
        while (!stop_ && att.Pump(500, on_frame)) {
        }
      }
      {
        std::lock_guard<std::mutex> lock(mu_);
        client_ = nullptr;
      }
    }
    close(fd);
    session_->OnDisconnected();
    if (!stop_ && ready) {
      std::cerr << "BLE: lost the link to " << options_.address
                << ". Reconnecting." << std::endl;
    }
    if (!stop_) Wait(options_.retry_ms);
  }
}

}  // namespace ble
}  // namespace mitty
