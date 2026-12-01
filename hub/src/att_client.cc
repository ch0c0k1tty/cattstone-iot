#include "att_client.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <utility>

namespace mitty {
namespace ble {
namespace {

// ATT opcodes.
constexpr uint8_t kErrorResponse = 0x01;
constexpr uint8_t kExchangeMtuRequest = 0x02;
constexpr uint8_t kExchangeMtuResponse = 0x03;
constexpr uint8_t kFindInformationRequest = 0x04;
constexpr uint8_t kFindInformationResponse = 0x05;
constexpr uint8_t kFindByTypeValueRequest = 0x06;
constexpr uint8_t kFindByTypeValueResponse = 0x07;
constexpr uint8_t kReadByTypeRequest = 0x08;
constexpr uint8_t kReadByTypeResponse = 0x09;
constexpr uint8_t kWriteRequest = 0x12;
constexpr uint8_t kWriteResponse = 0x13;
constexpr uint8_t kNotification = 0x1B;
constexpr uint8_t kIndication = 0x1D;
constexpr uint8_t kConfirmation = 0x1E;
constexpr uint8_t kWriteCommand = 0x52;
constexpr uint8_t kCommandFlag = 0x40;

// ATT error codes.
constexpr uint8_t kRequestNotSupported = 0x06;
constexpr uint8_t kAttributeNotFound = 0x0A;

// GATT declarations.
constexpr uint16_t kPrimaryService = 0x2800;
constexpr uint16_t kCharacteristic = 0x2803;
constexpr uint16_t kClientConfig = 0x2902;

// Characteristic properties.
constexpr uint8_t kPropWriteWithoutResponse = 0x04;
constexpr uint8_t kPropWrite = 0x08;
constexpr uint8_t kPropNotify = 0x10;

int64_t NowMs() {
  using std::chrono::duration_cast;
  using std::chrono::milliseconds;
  using std::chrono::steady_clock;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch())
      .count();
}

void Put16(std::vector<uint8_t>* out, uint16_t x) {
  out->push_back(static_cast<uint8_t>(x));
  out->push_back(static_cast<uint8_t>(x >> 8));
}

uint16_t Get16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

bool IsRequest(uint8_t opcode) {
  if (opcode & kCommandFlag) return false;  // commands get no answer
  switch (opcode) {
    case 0x02:
    case 0x04:
    case 0x06:
    case 0x08:
    case 0x0A:
    case 0x0C:
    case 0x0E:
    case 0x10:
    case 0x12:
    case 0x16:
    case 0x18:
    case 0x20:
      return true;
    default:
      return false;
  }
}

bool IsResponse(uint8_t opcode) {
  switch (opcode) {
    case 0x01:
    case 0x03:
    case 0x05:
    case 0x07:
    case 0x09:
    case 0x0B:
    case 0x0D:
    case 0x0F:
    case 0x11:
    case 0x13:
    case 0x17:
    case 0x19:
    case 0x21:
      return true;
    default:
      return false;
  }
}

std::string Hex16(uint16_t x) {
  static const char kDigits[] = "0123456789abcdef";
  std::string s = "0x";
  for (int shift = 12; shift >= 0; shift -= 4) s += kDigits[(x >> shift) & 0xF];
  return s;
}

}  // namespace

bool ParseUuid(const std::string& text, Uuid128* out) {
  std::vector<uint8_t> big_endian;
  int high = -1;
  for (char c : text) {
    if (c == '-') continue;
    int v;
    if (c >= '0' && c <= '9') {
      v = c - '0';
    } else if (c >= 'a' && c <= 'f') {
      v = c - 'a' + 10;
    } else if (c >= 'A' && c <= 'F') {
      v = c - 'A' + 10;
    } else {
      return false;
    }
    if (high < 0) {
      high = v;
    } else {
      big_endian.push_back(static_cast<uint8_t>(high * 16 + v));
      high = -1;
    }
  }
  if (big_endian.size() != 16 || high >= 0) return false;
  for (size_t i = 0; i < 16; ++i) (*out)[i] = big_endian[15 - i];
  return true;
}

namespace {
Uuid128 MustParse(const char* text) {
  Uuid128 u{};
  ParseUuid(text, &u);
  return u;
}
}  // namespace

Uuid128 BudServiceUuid() {
  return MustParse("a6810001-2b2c-4b1c-85ab-b4459cc0f550");
}
Uuid128 ToBudUuid() {
  return MustParse("a6810002-2b2c-4b1c-85ab-b4459cc0f550");
}
Uuid128 FromBudUuid() {
  return MustParse("a6810003-2b2c-4b1c-85ab-b4459cc0f550");
}

AttClient::AttClient(int fd) : fd_(fd) {
  if (pipe(wake_) == 0) {
    fcntl(wake_[0], F_SETFL, O_NONBLOCK);
    fcntl(wake_[1], F_SETFL, O_NONBLOCK);
  }
}

AttClient::~AttClient() {
  if (wake_[0] >= 0) close(wake_[0]);
  if (wake_[1] >= 0) close(wake_[1]);
}

void AttClient::Enqueue(std::vector<uint8_t> frame) {
  {
    std::lock_guard<std::mutex> lock(mu_);
    outbox_.push_back(std::move(frame));
  }
  Wake();
}

void AttClient::Wake() {
  const char byte = 1;
  if (wake_[1] >= 0) (void)!write(wake_[1], &byte, 1);
}

void AttClient::LimitMtu(uint16_t theirs) {
  if (theirs < 23) theirs = 23;  // the smallest MTU ATT allows
  if (!mtu_agreed_ || theirs < mtu_) mtu_ = theirs;
  if (mtu_ > kRequestedMtu) mtu_ = kRequestedMtu;
  mtu_agreed_ = true;
}

bool AttClient::SendPdu(const std::vector<uint8_t>& pdu) {
  for (;;) {
    const ssize_t n = send(fd_, pdu.data(), pdu.size(), 0);
    if (n == static_cast<ssize_t>(pdu.size())) return true;
    if (n < 0 && errno == EINTR) continue;
    return false;
  }
}

int AttClient::ReadPdu(int timeout_ms, std::vector<uint8_t>* pdu) {
  pollfd fds[2] = {{fd_, POLLIN, 0}, {wake_[0], POLLIN, 0}};
  const int ready = poll(fds, 2, timeout_ms < 0 ? 0 : timeout_ms);
  if (ready < 0) return errno == EINTR ? 0 : -1;
  if (fds[1].revents & POLLIN) {
    char drain[64];
    while (read(wake_[0], drain, sizeof(drain)) > 0) {
    }
  }
  if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL) &&
      !(fds[0].revents & POLLIN)) {
    return -1;
  }
  if (!(fds[0].revents & POLLIN)) return 0;
  uint8_t buf[600];
  const ssize_t n = recv(fd_, buf, sizeof(buf), 0);
  if (n <= 0) return (n < 0 && errno == EINTR) ? 0 : -1;
  pdu->assign(buf, buf + n);
  return 1;
}

bool AttClient::HandleIncoming(const std::vector<uint8_t>& pdu,
                               const FrameHandler& on_frame) {
  if (pdu.empty()) return false;
  const uint8_t opcode = pdu[0];
  if (opcode == kNotification || opcode == kIndication) {
    if (pdu.size() >= 3 && Get16(&pdu[1]) == from_bud_handle_ &&
        from_bud_handle_ != 0) {
      on_frame(pdu.data() + 3, pdu.size() - 3);
    }
    if (opcode == kIndication) SendPdu({kConfirmation});
    return false;
  }
  if (opcode == kExchangeMtuRequest && pdu.size() >= 3) {
    // The bud may ask too. Both sides use the smaller of the two.
    const uint16_t theirs = Get16(&pdu[1]);
    std::vector<uint8_t> rsp = {kExchangeMtuResponse};
    Put16(&rsp, kRequestedMtu);
    SendPdu(rsp);
    LimitMtu(theirs);
    return false;
  }
  if (IsRequest(opcode)) {
    // The hub has no GATT server of its own.
    std::vector<uint8_t> rsp = {kErrorResponse, opcode, 0, 0};
    rsp.push_back(opcode == kReadByTypeRequest || opcode == 0x10 ||
                          opcode == kFindInformationRequest ||
                          opcode == kFindByTypeValueRequest
                      ? kAttributeNotFound
                      : kRequestNotSupported);
    SendPdu(rsp);
    return false;
  }
  if (opcode == kWriteResponse && request_in_flight_) {
    request_in_flight_ = false;  // a frame written with Write Request
    return false;
  }
  if (opcode == kErrorResponse && request_in_flight_ && pdu.size() >= 2 &&
      pdu[1] == kWriteRequest) {
    request_in_flight_ = false;
    return false;
  }
  return IsResponse(opcode);
}

std::string AttClient::Transact(const std::vector<uint8_t>& request,
                                uint8_t response_opcode, int64_t deadline_ms,
                                const FrameHandler& on_frame,
                                std::vector<uint8_t>* response,
                                uint8_t* att_error) {
  *att_error = 0;
  if (!SendPdu(request)) return "the link closed";
  for (;;) {
    const int64_t left = deadline_ms - NowMs();
    if (left <= 0) return "the bud did not answer in time";
    std::vector<uint8_t> pdu;
    const int got = ReadPdu(static_cast<int>(left), &pdu);
    if (got < 0) return "the link closed";
    if (got == 0 || !HandleIncoming(pdu, on_frame)) continue;
    if (pdu[0] == response_opcode) {
      *response = std::move(pdu);
      return "";
    }
    if (pdu[0] == kErrorResponse && pdu.size() >= 5 && pdu[1] == request[0]) {
      *att_error = pdu[4];
      return "the bud answered with ATT error " + Hex16(pdu[4]);
    }
    // A response to something else. Ignore it.
  }
}

std::string AttClient::Setup(int timeout_ms, const FrameHandler& on_frame) {
  const int64_t deadline = NowMs() + timeout_ms;
  std::vector<uint8_t> rsp;
  uint8_t err = 0;

  // 1. MTU.
  std::vector<uint8_t> req = {kExchangeMtuRequest};
  Put16(&req, kRequestedMtu);
  std::string e =
      Transact(req, kExchangeMtuResponse, deadline, on_frame, &rsp, &err);
  if (e.empty() && rsp.size() >= 3) {
    LimitMtu(Get16(&rsp[1]));
  } else if (err == 0) {
    return "MTU exchange failed: " + e;
  }
  if (mtu_ < kMinimumMtu) {
    return "the bud allows an MTU of " + std::to_string(mtu_) +
           ", and frames need " + std::to_string(kMinimumMtu) +
           ". On the bud, call BLEDevice::setMTU(247).";
  }

  // 2. The bud service.
  const Uuid128 service = BudServiceUuid();
  req = {kFindByTypeValueRequest};
  Put16(&req, 0x0001);
  Put16(&req, 0xFFFF);
  Put16(&req, kPrimaryService);
  req.insert(req.end(), service.begin(), service.end());
  e = Transact(req, kFindByTypeValueResponse, deadline, on_frame, &rsp, &err);
  if (err == kAttributeNotFound) return "the bud has no Mitty bud service";
  if (!e.empty()) return "finding the service failed: " + e;
  if (rsp.size() < 5) return "the bud sent a bad service list";
  const uint16_t service_start = Get16(&rsp[1]);
  const uint16_t service_end = Get16(&rsp[3]);

  // 3. Its characteristics.
  struct Characteristic {
    uint16_t decl = 0, value = 0;
    uint8_t props = 0;
    bool is_to_bud = false, is_from_bud = false;
  };
  std::vector<Characteristic> chars;
  const Uuid128 to_bud = ToBudUuid();
  const Uuid128 from_bud = FromBudUuid();
  uint32_t start = service_start;
  while (start <= service_end) {
    req = {kReadByTypeRequest};
    Put16(&req, static_cast<uint16_t>(start));
    Put16(&req, service_end);
    Put16(&req, kCharacteristic);
    e = Transact(req, kReadByTypeResponse, deadline, on_frame, &rsp, &err);
    if (err == kAttributeNotFound) break;
    if (!e.empty()) return "finding characteristics failed: " + e;
    if (rsp.size() < 2 || rsp[1] < 5) return "the bud sent a bad list";
    const size_t len = rsp[1];
    uint16_t last = 0;
    for (size_t i = 2; i + len <= rsp.size(); i += len) {
      Characteristic c;
      c.decl = Get16(&rsp[i]);
      c.props = rsp[i + 2];
      c.value = Get16(&rsp[i + 3]);
      if (len == 21) {
        c.is_to_bud = std::equal(to_bud.begin(), to_bud.end(), &rsp[i + 5]);
        c.is_from_bud =
            std::equal(from_bud.begin(), from_bud.end(), &rsp[i + 5]);
      }
      chars.push_back(c);
      last = c.decl;
    }
    if (last == 0 || last >= service_end) break;
    start = static_cast<uint32_t>(last) + 1;
  }

  uint16_t cccd_search_end = service_end;
  for (size_t i = 0; i < chars.size(); ++i) {
    if (chars[i].is_to_bud) {
      to_bud_handle_ = chars[i].value;
      write_command_ = chars[i].props & kPropWriteWithoutResponse;
      if (!write_command_ && !(chars[i].props & kPropWrite)) {
        return "the To bud characteristic can't be written";
      }
    }
    if (chars[i].is_from_bud) {
      from_bud_handle_ = chars[i].value;
      if (!(chars[i].props & kPropNotify)) {
        return "the From bud characteristic doesn't notify";
      }
      cccd_search_end = i + 1 < chars.size()
                            ? static_cast<uint16_t>(chars[i + 1].decl - 1)
                            : service_end;
    }
  }
  if (to_bud_handle_ == 0) return "the bud has no To bud characteristic";
  if (from_bud_handle_ == 0) return "the bud has no From bud characteristic";

  // 4. Its notification switch (CCCD).
  uint16_t cccd = 0;
  start = static_cast<uint32_t>(from_bud_handle_) + 1;
  while (cccd == 0 && start <= cccd_search_end) {
    req = {kFindInformationRequest};
    Put16(&req, static_cast<uint16_t>(start));
    Put16(&req, cccd_search_end);
    e = Transact(req, kFindInformationResponse, deadline, on_frame, &rsp, &err);
    if (err == kAttributeNotFound) break;
    if (!e.empty()) return "finding the notification switch failed: " + e;
    if (rsp.size() < 2) return "the bud sent a bad descriptor list";
    const size_t len = rsp[1] == 1 ? 4 : 18;
    uint16_t last = 0;
    for (size_t i = 2; i + len <= rsp.size(); i += len) {
      last = Get16(&rsp[i]);
      if (len == 4 && Get16(&rsp[i + 2]) == kClientConfig) cccd = last;
    }
    if (last == 0 || last >= cccd_search_end) break;
    start = static_cast<uint32_t>(last) + 1;
  }
  if (cccd == 0) return "the From bud characteristic has no CCCD (0x2902)";

  // 5. Turn on notifications.
  req = {kWriteRequest};
  Put16(&req, cccd);
  Put16(&req, 0x0001);
  e = Transact(req, kWriteResponse, deadline, on_frame, &rsp, &err);
  if (!e.empty()) return "turning on notifications failed: " + e;
  return "";
}

void AttClient::FlushOutbox() {
  for (;;) {
    if (request_in_flight_) return;  // one Write Request at a time
    std::vector<uint8_t> frame;
    {
      std::lock_guard<std::mutex> lock(mu_);
      if (outbox_.empty()) return;
      frame = std::move(outbox_.front());
      outbox_.pop_front();
    }
    if (frame.size() + 3 > mtu_) continue;  // can't happen with MTU >= 67
    std::vector<uint8_t> pdu = {write_command_ ? kWriteCommand : kWriteRequest};
    Put16(&pdu, to_bud_handle_);
    pdu.insert(pdu.end(), frame.begin(), frame.end());
    if (!SendPdu(pdu)) return;
    if (!write_command_) {
      request_in_flight_ = true;
      request_sent_ms_ = NowMs();
    }
  }
}

bool AttClient::Pump(int timeout_ms, const FrameHandler& on_frame) {
  // ATT gives up on a link after 30 seconds without a response.
  if (request_in_flight_ && NowMs() - request_sent_ms_ > 30000) return false;
  FlushOutbox();
  std::vector<uint8_t> pdu;
  const int got = ReadPdu(timeout_ms, &pdu);
  if (got < 0) return false;
  if (got > 0) HandleIncoming(pdu, on_frame);
  FlushOutbox();
  return true;
}

}  // namespace ble
}  // namespace mitty
