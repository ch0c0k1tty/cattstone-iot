#include "bud_session.h"

#include <algorithm>
#include <iostream>
#include <utility>

namespace mitty {
namespace {

constexpr uint16_t kPumpType = 0x0002;
constexpr uint8_t kMainMember = 1;

}  // namespace

BudSession::BudSession(BudSessionConfig config, uint32_t first_counter)
    : config_(std::move(config)),
      codec_(config_.key),
      next_counter_(first_counter) {}

void BudSession::OnConnected() {
  std::lock_guard<std::mutex> lock(mu_);
  events_.push_back(Event{Event::kConnected, {}});
}

void BudSession::OnDisconnected() {
  std::lock_guard<std::mutex> lock(mu_);
  events_.push_back(Event{Event::kDisconnected, {}});
}

void BudSession::OnFrame(bud::Frame frame) {
  std::lock_guard<std::mutex> lock(mu_);
  events_.push_back(Event{Event::kFrame, std::move(frame)});
}

void BudSession::sendOutput(const OutputRequest& request) {
  std::lock_guard<std::mutex> lock(mu_);
  requests_.push_back(request);
}

void BudSession::Step(Hub& hub, int64_t now_ms) {
  std::deque<Event> events;
  std::deque<OutputRequest> requests;
  {
    std::lock_guard<std::mutex> lock(mu_);
    events.swap(events_);
    requests.swap(requests_);
  }

  for (const Event& e : events) {
    switch (e.kind) {
      case Event::kConnected:
        // A new connection starts fresh, so a bud that restarted and lost its
        // counter still works. This is a prototype shortcut.
        connected_ = true;
        synced_ = false;
        have_bud_counter_ = false;
        type_by_component_.clear();
        component_by_part_.clear();
        outstanding_.clear();
        break;
      case Event::kDisconnected:
        connected_ = false;
        outstanding_.clear();
        if (online_) {
          online_ = false;
          hub.setBudOnline(config_.bud_id, false);
        }
        break;
      case Event::kFrame:
        if (connected_) HandleFrame(hub, e.frame);
        break;
    }
  }

  // Hub calls above can queue new requests, so pick those up too.
  {
    std::lock_guard<std::mutex> lock(mu_);
    while (!requests_.empty()) {
      requests.push_back(std::move(requests_.front()));
      requests_.pop_front();
    }
  }
  for (const OutputRequest& r : requests) StartCommand(r, now_ms);
  ResendDue(now_ms);
}

void BudSession::HandleFrame(Hub& hub, const bud::Frame& frame) {
  ++stats_.frames_in;
  const bud::DecodeResult d = codec_.Decode(frame);
  switch (d.status) {
    case bud::DecodeStatus::kOk:
      break;
    case bud::DecodeStatus::kBadTag:
      ++stats_.bad_tags;  // could be anyone, so don't answer
      return;
    case bud::DecodeStatus::kBadVersion:
      SendRefuse(d.header_counter, bud::RefuseReason::kUnsupportedVersion);
      return;
    case bud::DecodeStatus::kBadValue:
      SendRefuse(d.header_counter, bud::RefuseReason::kValueOutOfRange);
      return;
    case bud::DecodeStatus::kBadLength:
    case bud::DecodeStatus::kBadMessageType:
      SendRefuse(d.header_counter, bud::RefuseReason::kMalformed);
      return;
  }

  const bud::Message& m = d.message;
  if (m.flags & bud::kFromHub) return;  // our own frame came back

  const bool is_reply =
      m.type == bud::MessageType::kAck || m.type == bud::MessageType::kRefuse;
  if (have_bud_counter_ && m.counter <= bud_counter_) {
    if (is_reply) return;  // a stale reply, nothing to do
    if (m.counter < bud_counter_) {
      SendRefuse(m.counter, bud::RefuseReason::kDuplicateOrOutdated);
    } else if (m.flags & bud::kAckRequired) {
      SendAck(m.counter);  // our ACK was probably lost
    }
    return;
  }
  have_bud_counter_ = true;
  bud_counter_ = m.counter;

  switch (m.type) {
    case bud::MessageType::kHello:
      HandleHello(hub, m);
      return;
    case bud::MessageType::kDescribe:
      HandleDescribe(m);
      return;
    case bud::MessageType::kReading:
      HandleReading(hub, m);
      return;
    case bud::MessageType::kApplied:
      HandleApplied(hub, m);
      return;
    case bud::MessageType::kAck:
      HandleAck(m);
      return;
    case bud::MessageType::kRefuse:
      HandleRefuse(hub, m);
      return;
    case bud::MessageType::kMoment:
    case bud::MessageType::kFault:
      if (m.flags & bud::kAckRequired) SendAck(m.counter);
      return;
    case bud::MessageType::kCommand:
    case bud::MessageType::kSync:
      SendRefuse(m.counter, bud::RefuseReason::kMalformed);  // hub-only types
      return;
  }
}

void BudSession::HandleHello(Hub& hub, const bud::Message& m) {
  if (m.flags & bud::kAckRequired) SendAck(m.counter);
  if (!online_) {
    online_ = true;
    hub.setBudOnline(config_.bud_id, true);
  }
  synced_ = false;
  if (!type_by_component_.empty()) {
    SendSync();
    synced_ = true;
  }
}

void BudSession::HandleDescribe(const bud::Message& m) {
  if (m.component == 0) {
    SendRefuse(m.counter, bud::RefuseReason::kUnknownComponentOrMember);
    return;
  }
  type_by_component_[m.component] = m.component_type;
  const auto part = config_.part_by_type.find(m.component_type);
  if (part != config_.part_by_type.end()) {
    component_by_part_[part->second] = m.component;
  } else {
    std::cerr << "BLE: bud described component " << m.component << " with type "
              << m.component_type << ", which has no hub part. Ignoring it.\n";
  }
  if (m.flags & bud::kAckRequired) SendAck(m.counter);
  if (!synced_) {
    SendSync();
    synced_ = true;
  }
}

void BudSession::HandleReading(Hub& hub, const bud::Message& m) {
  if (type_by_component_.count(m.component) == 0 || m.member != kMainMember) {
    SendRefuse(m.counter, bud::RefuseReason::kUnknownComponentOrMember);
    return;
  }
  const std::string part = PartFor(m.component);
  double value = 0;
  bool known = true;
  switch (m.value.type) {
    case bud::ValueType::kUnknown:
      known = false;
      break;
    case bud::ValueType::kScaled:
      value = m.value.number / 1000.0;
      break;
    case bud::ValueType::kInt:
      value = m.value.number;
      break;
    case bud::ValueType::kBool:
    case bud::ValueType::kNamed:
      SendRefuse(m.counter, bud::RefuseReason::kValueOutOfRange);
      return;
  }
  if (m.flags & bud::kAckRequired) SendAck(m.counter);
  if (known && !part.empty()) hub.onReading(part, value);
}

void BudSession::HandleApplied(Hub& hub, const bud::Message& m) {
  const auto type = type_by_component_.find(m.component);
  if (type == type_by_component_.end() || type->second != kPumpType ||
      m.member != kMainMember) {
    SendRefuse(m.counter, bud::RefuseReason::kUnknownComponentOrMember);
    return;
  }
  if (m.value.type != bud::ValueType::kBool) {
    SendRefuse(m.counter, bud::RefuseReason::kValueOutOfRange);
    return;
  }
  if (m.flags & bud::kAckRequired) SendAck(m.counter);

  // An APPLIED answers our COMMAND if it came after the ACK, or if it matches
  // the command (the ACK may have been lost). Anything else is the bud acting
  // on its own, like its timer ending a run.
  std::string command_id;
  const bool on = m.value.number != 0;
  const auto out = outstanding_.find(m.component);
  if (out != outstanding_.end() &&
      (out->second.acked || out->second.on == on)) {
    command_id = out->second.command_id;
    outstanding_.erase(out);
  }
  const std::string part = PartFor(m.component);
  if (!part.empty()) {
    hub.onOutputReport(part, on ? "on" : "off", command_id);
  }
}

void BudSession::HandleAck(const bud::Message& m) {
  for (auto& kv : outstanding_) {
    if (kv.second.counter == m.ref_counter) kv.second.acked = true;
  }
}

void BudSession::HandleRefuse(Hub& hub, const bud::Message& m) {
  for (auto it = outstanding_.begin(); it != outstanding_.end(); ++it) {
    if (it->second.counter != m.ref_counter) continue;
    const std::string command_id = it->second.command_id;
    outstanding_.erase(it);
    hub.onOutputRefused(command_id, bud::RefuseReasonName(m.reason));
    return;
  }
  std::cerr << "BLE: bud refused frame " << m.ref_counter << " ("
            << bud::RefuseReasonName(m.reason) << ")\n";
}

void BudSession::StartCommand(const OutputRequest& request, int64_t now_ms) {
  if (!connected_ || !online_) return;  // the hub fails or expires it
  if (request.expiresAtMs <= now_ms) return;
  const auto component = component_by_part_.find(request.partId);
  if (component == component_by_part_.end()) {
    std::cerr << "BLE: the bud has no component for " << request.partId << "\n";
    return;
  }
  Outstanding out;
  out.counter = next_counter_++;
  out.command_id = request.commandId;
  out.on = request.state == "on";
  // The bud runs the pump only for a stated time, and
  // refuses an on without one.
  if (out.on) {
    out.duration_s =
        static_cast<uint16_t>(std::clamp(request.durationSeconds, 0, 0xFFFF));
  }
  out.expires_at_ms = request.expiresAtMs;
  out.last_sent_ms = now_ms;
  outstanding_[component->second] = out;  // replaces an older command
  SendCommand(component->second, out, false);
}

void BudSession::ResendDue(int64_t now_ms) {
  for (auto it = outstanding_.begin(); it != outstanding_.end();) {
    Outstanding& out = it->second;
    if (now_ms >= out.expires_at_ms) {
      it = outstanding_.erase(it);  // the hub expires the command itself
      continue;
    }
    if (connected_ && !out.acked &&
        now_ms - out.last_sent_ms >= config_.resend_interval_ms) {
      out.last_sent_ms = now_ms;
      ++stats_.resends;
      SendCommand(it->first, out, true);
    }
    ++it;
  }
}

void BudSession::SendCommand(uint16_t component, const Outstanding& out,
                             bool retransmit) {
  bud::Message m;
  m.type = bud::MessageType::kCommand;
  m.flags = bud::kAckRequired | bud::kFromHub;
  if (retransmit) m.flags |= bud::kRetransmit;
  m.counter = out.counter;  // a resend keeps its counter
  m.component = component;
  m.member = kMainMember;
  m.value = bud::Value{bud::ValueType::kBool, out.on ? 1 : 0};
  m.duration_s = out.duration_s;
  const bud::Frame frame = codec_.Encode(m);
  if (link_ && link_->SendFrame(frame)) ++stats_.frames_out;
}

void BudSession::SendAck(uint32_t ref_counter) {
  bud::Message m;
  m.type = bud::MessageType::kAck;
  m.ref_counter = ref_counter;
  Send(m);
}

void BudSession::SendRefuse(uint32_t ref_counter, bud::RefuseReason reason) {
  bud::Message m;
  m.type = bud::MessageType::kRefuse;
  m.ref_counter = ref_counter;
  m.reason = static_cast<uint8_t>(reason);
  ++stats_.refusals_sent;
  Send(m);
}

void BudSession::SendSync() {
  bud::Message m;
  m.type = bud::MessageType::kSync;
  Send(m);
}

void BudSession::Send(bud::Message m) {
  m.flags |= bud::kFromHub;
  m.counter = next_counter_++;
  const bud::Frame frame = codec_.Encode(m);
  if (link_ && link_->SendFrame(frame)) ++stats_.frames_out;
}

std::string BudSession::PartFor(uint16_t component) const {
  const auto type = type_by_component_.find(component);
  if (type == type_by_component_.end()) return "";
  const auto part = config_.part_by_type.find(type->second);
  return part == config_.part_by_type.end() ? "" : part->second;
}

}  // namespace mitty
