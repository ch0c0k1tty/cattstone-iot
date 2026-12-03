#include "hub.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <random>

namespace mitty {

// ---- Time helpers --------------------------------------------------------

int64_t SystemClock::nowMs() const {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

std::string formatIso(int64_t epochMs) {
    time_t secs = static_cast<time_t>(epochMs / 1000);
    int ms = static_cast<int>(epochMs % 1000);
    if (ms < 0) ms += 1000;
    struct tm tmv;
    gmtime_r(&secs, &tmv);
    char buf[96];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ",
                  tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                  tmv.tm_hour, tmv.tm_min, tmv.tm_sec, ms);
    return buf;
}

std::optional<int64_t> parseIso(const std::string& text) {
    int y, mo, d, h, mi, s;
    int consumed = 0;
    if (std::sscanf(text.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d%n", &y, &mo, &d, &h, &mi, &s, &consumed) != 6)
        return std::nullopt;
    size_t pos = static_cast<size_t>(consumed);
    int ms = 0;
    if (pos < text.size() && text[pos] == '.') {
        ++pos;
        int digits = 0;
        while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
            if (digits < 3) { ms = ms * 10 + (text[pos] - '0'); ++digits; }
            ++pos;
        }
        while (digits < 3 && digits > 0) { ms *= 10; ++digits; }
    }
    if (pos + 1 != text.size() || text[pos] != 'Z') return std::nullopt;
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 60) return std::nullopt;
    struct tm tmv {};
    tmv.tm_year = y - 1900; tmv.tm_mon = mo - 1; tmv.tm_mday = d;
    tmv.tm_hour = h; tmv.tm_min = mi; tmv.tm_sec = s;
    time_t t = timegm(&tmv);
    if (t == static_cast<time_t>(-1)) return std::nullopt;
    return static_cast<int64_t>(t) * 1000 + ms;
}

// ---- Readings ---------------------------------------------------------------

Reading readingOf(const Part& sensor, const Bud* bud, int64_t nowMs) {
    Reading r;
    if (!sensor.everReported) { r.reason = "never_reported"; return r; }
    r.ageMs = nowMs - sensor.reportedAtMs;
    if (r.ageMs < 0) r.ageMs = 0;
    if (bud && !bud->online) { r.reason = "offline"; return r; }
    if (sensor.outOfRange) { r.reason = "out_of_range"; return r; }
    if (r.ageMs > sensor.staleAfterMs) { r.reason = "stale"; return r; }
    r.known = true;
    r.value = sensor.value;
    return r;
}

// ---- Hub ------------------------------------------------------------------

static constexpr int64_t kMinTrustedClockMs = 1704067200000LL;  // 2024-01-01
static constexpr int64_t kMaxCommandAheadMs = 5 * 60 * 1000;

Hub::Hub(const Clock& clock, BudTransport& transport, WateringConfig watering)
    : clock_(clock), transport_(transport), watering_(std::move(watering)) {
    nextWateringCheckMs_ = clock_.nowMs() + watering_.intervalMs;
}

void Hub::loadDemoHousehold() {
    std::lock_guard<std::mutex> lock(mu_);
    buds_.clear();
    parts_.clear();
    history_.clear();

    Bud bud;
    bud.id = "windowsill";
    bud.name = "Windowsill";
    bud.partIds = {"fern-soil", "tank", "plant-pump"};
    buds_.push_back(bud);

    Part soil;
    soil.id = "fern-soil"; soil.name = "Fern soil"; soil.budId = "windowsill";
    soil.partTypeId = "soil-moisture"; soil.kind = PartKind::Sensor;
    soil.property = "moisture"; soil.unit = "%";
    parts_.push_back(soil);

    Part tank;
    tank.id = "tank"; tank.name = "Tank"; tank.budId = "windowsill";
    tank.partTypeId = "tank-level"; tank.kind = PartKind::Sensor;
    tank.property = "level"; tank.unit = "%";
    if (watering_.demoFixedTank) tank.name = "Tank (demo value, not measured)";
    parts_.push_back(tank);

    Part pump;
    pump.id = "plant-pump"; pump.name = "Plant pump"; pump.budId = "windowsill";
    pump.partTypeId = "pump"; pump.kind = PartKind::Actor;
    pump.maxRunSeconds = 30;
    parts_.push_back(pump);

    nextWateringCheckMs_ = clock_.nowMs() + watering_.intervalMs;
    logLocked("config_change", "", "Loaded demo household");
    if (watering_.demoFixedTank)
        logLocked("config_change", watering_.tankPartId,
                  "DEMO: the tank level is fixed and not measured. The hub cannot detect an empty tank.");
}

Part* Hub::findPart(const std::string& id) {
    for (auto& p : parts_) if (p.id == id) return &p;
    return nullptr;
}
const Part* Hub::findPart(const std::string& id) const {
    for (const auto& p : parts_) if (p.id == id) return &p;
    return nullptr;
}
Bud* Hub::findBud(const std::string& id) {
    for (auto& b : buds_) if (b.id == id) return &b;
    return nullptr;
}
const Bud* Hub::findBud(const std::string& id) const {
    for (const auto& b : buds_) if (b.id == id) return &b;
    return nullptr;
}

std::string Hub::newId(const char* prefix) {
    static const std::string tag = [] {
        std::random_device rd;
        char buf[16];
        std::snprintf(buf, sizeof buf, "%04x", rd() & 0xffff);
        return std::string(buf);
    }();
    char buf[48];
    std::snprintf(buf, sizeof buf, "%s-%s-%06llu", prefix, tag.c_str(),
                  static_cast<unsigned long long>(++counter_));
    return buf;
}

void Hub::logLocked(const std::string& type, const std::string& partId, const std::string& message) {
    ActivityEntry e;
    e.id = newId("act");
    e.type = type;
    e.partId = partId;
    e.message = message;
    e.atMs = clock_.nowMs();
    activity_.push_back(std::move(e));
    while (activity_.size() > kMaxActivity) activity_.pop_front();
}

void Hub::recordSensorLocked(const Part& sensor, bool known) {
    const int64_t now = clock_.nowMs();
    auto& h = history_[sensor.id];
    if (!h.empty() && h.back().known == known && now - h.back().atMs < kHistoryMinIntervalMs) return;
    HistoryPoint pt;
    pt.atMs = now;
    pt.known = known;
    pt.value = known ? sensor.value : 0;
    h.push_back(pt);
    while (h.size() > kMaxHistoryPerPart) h.pop_front();
}

void Hub::recordActorLocked(const Part& actor, const std::string& state, const std::string& source) {
    auto& h = history_[actor.id];
    if (!h.empty() && h.back().state == state) return;
    HistoryPoint pt;
    pt.atMs = clock_.nowMs();
    pt.state = state;
    pt.source = source;
    h.push_back(pt);
    while (h.size() > kMaxHistoryPerPart) h.pop_front();
}

std::vector<HistoryPoint> Hub::history(const std::string& partId, int64_t fromMs, int64_t toMs, size_t limit) const {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<HistoryPoint> out;
    auto it = history_.find(partId);
    if (it == history_.end()) return out;
    for (const auto& pt : it->second) if (pt.atMs >= fromMs && pt.atMs <= toMs) out.push_back(pt);
    if (out.size() > limit) out.erase(out.begin(), out.end() - static_cast<std::ptrdiff_t>(limit));
    return out;
}

// Returns an empty string when the pump may run, otherwise a plain-language reason.
std::string Hub::safetyBlockLocked(const Part&) const {
    const Part* tank = findPart(watering_.tankPartId);
    if (!tank) return "Pump cannot run because the tank sensor is not set up.";
    Reading r = readingOf(*tank, findBud(tank->budId), clock_.nowMs());
    if (!r.known) return "Pump cannot run while the tank level is unknown.";
    if (r.value < watering_.tankLowBelowPercent) return "Pump cannot run while the tank is low.";
    return "";
}

void Hub::sendLocked(const Part& pump, const Command& cmd) {
    OutputRequest req;
    req.budId = pump.budId;
    req.partId = pump.id;
    req.commandId = cmd.id;
    req.state = cmd.requestedState;
    req.durationSeconds = cmd.durationSeconds;
    req.expiresAtMs = cmd.expiresMs;
    transport_.sendOutput(req);
}

CommandResult Hub::issueLocked(const std::string& partId, const CommandInput& in, const std::string& source) {
    CommandResult res;
    auto fail = [&](int status, const char* code, const std::string& msg) {
        res.ok = false; res.httpStatus = status; res.code = code; res.message = msg;
        return res;
    };
    const int64_t now = clock_.nowMs();

    Part* part = findPart(partId);
    if (!part) return fail(404, "not_found", "That part does not exist.");
    if (part->kind != PartKind::Actor) return fail(409, "not_actor", part->name + " cannot be commanded.");
    if (in.state != "on" && in.state != "off") return fail(400, "invalid_state", "State must be \"on\" or \"off\".");

    if (!in.idempotencyKey.empty()) {
        auto it = idempotency_.find(in.idempotencyKey);
        if (it != idempotency_.end()) {
            auto cit = commands_.find(it->second);
            if (cit != commands_.end() && cit->second.partId == partId) {
                res.ok = true; res.httpStatus = 202; res.command = cit->second;
                return res;
            }
        }
    }

    if (now < kMinTrustedClockMs)
        return fail(422, "clock_untrusted", "The hub clock is not set, so timed commands are unavailable.");
    if (in.expiresAtMs <= now) return fail(422, "expired_command", "This command has expired. Submit a new request.");
    if (in.expiresAtMs > now + kMaxCommandAheadMs)
        return fail(422, "expiry_too_far", "The command expiry is too far in the future.");

    const Bud* bud = findBud(part->budId);
    if (!bud || !bud->online) return fail(503, "bud_unavailable", (bud ? bud->name : part->budId) + " is offline.");

    if (in.state == "on") {
        if (in.durationSeconds < 1 || in.durationSeconds > part->maxRunSeconds || in.durationSeconds > kMaxCommandSeconds)
            return fail(422, "invalid_duration",
                        "Duration must be between 1 and " + std::to_string(part->maxRunSeconds) + " seconds.");
        std::string block = safetyBlockLocked(*part);
        if (!block.empty()) return fail(409, "safety_limit", block);
        if (part->pending || part->desired == "on")
            return fail(409, "actor_busy", part->name + " is already running or waiting for confirmation.");
    }

    // A new request replaces any request still waiting for confirmation.
    if (!part->activeCommand.empty()) {
        auto old = commands_.find(part->activeCommand);
        if (old != commands_.end() && old->second.status == "pending") {
            old->second.status = "failed";
            old->second.reason = "superseded";
            old->second.updatedMs = now;
        }
    }

    Command cmd;
    cmd.id = newId("cmd");
    cmd.partId = partId;
    cmd.requestedState = in.state;
    cmd.status = "pending";
    cmd.source = source;
    cmd.durationSeconds = in.state == "on" ? in.durationSeconds : 0;
    cmd.createdMs = cmd.updatedMs = now;
    cmd.expiresMs = in.expiresAtMs;

    part->desired = in.state;
    part->pending = true;
    part->activeCommand = cmd.id;
    if (in.state == "off") part->runEndsAtMs = 0;

    commands_[cmd.id] = cmd;
    commandOrder_.push_back(cmd.id);
    while (commandOrder_.size() > kMaxCommands) {
        const std::string oldest = commandOrder_.front();
        commands_.erase(oldest);
        for (auto it = idempotency_.begin(); it != idempotency_.end();) {
            if (it->second == oldest) it = idempotency_.erase(it); else ++it;
        }
        commandOrder_.pop_front();
    }
    if (!in.idempotencyKey.empty()) idempotency_[in.idempotencyKey] = cmd.id;

    logLocked("command", partId, source + " requested " + part->name + " " + in.state +
              (in.state == "on" ? " for " + std::to_string(in.durationSeconds) + "s" : ""));
    sendLocked(*part, cmd);

    res.ok = true; res.httpStatus = 202; res.command = cmd;
    return res;
}

CommandResult Hub::submitCommand(const std::string& partId, const CommandInput& input, const std::string& source) {
    std::lock_guard<std::mutex> lock(mu_);
    return issueLocked(partId, input, source);
}

bool Hub::onReading(const std::string& partId, double value) {
    std::lock_guard<std::mutex> lock(mu_);
    Part* p = findPart(partId);
    if (!p || p->kind != PartKind::Sensor || !std::isfinite(value)) return false;
    if (watering_.demoFixedTank && partId == watering_.tankPartId) return true;  // the demo value replaces it
    const int64_t now = clock_.nowMs();
    p->everReported = true;
    p->reportedAtMs = now;
    p->value = value;
    p->outOfRange = (p->unit == "%" && (value < 0 || value > 100));
    if (Bud* b = findBud(p->budId)) b->lastSeenMs = now;
    recordSensorLocked(*p, !p->outOfRange);
    if (partId == watering_.tankPartId) enforceSafetyLocked();
    return true;
}

bool Hub::setBudOnline(const std::string& budId, bool online) {
    std::lock_guard<std::mutex> lock(mu_);
    Bud* b = findBud(budId);
    if (!b) return false;
    const int64_t now = clock_.nowMs();
    if (b->online == online) { if (online) b->lastSeenMs = now; return true; }
    b->online = online;
    b->lastSeenMs = now;
    if (!online) {
        for (const auto& pid : b->partIds) {
            Part* p = findPart(pid);
            if (!p) continue;
            if (p->kind == PartKind::Sensor) {
                if (p->everReported) recordSensorLocked(*p, false);
                continue;
            }
            if (p->reported) recordActorLocked(*p, "", "system");
            p->reported.reset();
            p->pending = false;
            p->runEndsAtMs = 0;
            p->activeCommand.clear();
        }
        failPendingForBudLocked(budId, "bud_offline");
        logLocked("offline", "", b->name + " went offline");
    } else {
        logLocked("online", "", b->name + " is online");
        applyDemoTankLocked();
    }
    return true;
}

// Keeps the made-up tank reading fresh. It stays unknown while the bud is offline.
void Hub::applyDemoTankLocked() {
    if (!watering_.demoFixedTank) return;
    Part* tank = findPart(watering_.tankPartId);
    if (!tank) return;
    const Bud* bud = findBud(tank->budId);
    if (!bud || !bud->online) return;
    tank->everReported = true;
    tank->reportedAtMs = clock_.nowMs();
    tank->value = watering_.demoTankPercent;
    tank->outOfRange = false;
    recordSensorLocked(*tank, true);
}

void Hub::failPendingForBudLocked(const std::string& budId, const std::string& reason) {
    const int64_t now = clock_.nowMs();
    for (auto& kv : commands_) {
        Command& c = kv.second;
        if (c.status != "pending") continue;
        const Part* p = findPart(c.partId);
        if (p && p->budId == budId) { c.status = "failed"; c.reason = reason; c.updatedMs = now; }
    }
}

bool Hub::onOutputReport(const std::string& partId, const std::string& state, const std::string& commandId) {
    std::lock_guard<std::mutex> lock(mu_);
    Part* p = findPart(partId);
    if (!p || p->kind != PartKind::Actor) return false;
    if (state != "on" && state != "off") return false;
    const int64_t now = clock_.nowMs();
    if (Bud* b = findBud(p->budId)) b->lastSeenMs = now;
    p->reported = state;

    auto it = commandId.empty() ? commands_.end() : commands_.find(commandId);
    const bool matched = it != commands_.end() && it->second.partId == partId && it->second.status == "pending";
    recordActorLocked(*p, state, matched && it->second.source == "user" ? "person" : "system");

    if (matched) {
        Command& c = it->second;
        c.updatedMs = now;
        if (p->activeCommand == c.id) { p->pending = false; p->activeCommand.clear(); }
        if (state == c.requestedState) {
            c.status = "applied";
            if (state == "on") {
                p->lastOnAtMs = now;
                p->runEndsAtMs = now + static_cast<int64_t>(c.durationSeconds) * 1000;
            }
            logLocked("command", partId, p->name + " confirmed " + state);
        } else {
            c.status = "failed";
            c.reason = "bud_reported_" + state;
            p->desired = state;
            logLocked("fault", partId, p->name + " reported " + state + " instead of " + c.requestedState);
        }
        return true;
    }

    // Report with no matching pending command: the bud acted on its own (for example a failsafe).
    if (state == "off" && p->desired == "on" && !p->pending) {
        p->desired = "off";
        p->runEndsAtMs = 0;
        logLocked("safe_state", partId, p->name + " turned off on its own");
    } else if (state == "on" && p->desired == "off" && !p->pending) {
        logLocked("fault", partId, p->name + " turned on without a request");
        enforceSafetyLocked();
        if (!p->pending) {  // not already being stopped for a safety reason
            CommandInput in;
            in.state = "off";
            in.expiresAtMs = now + watering_.commandTtlSeconds * 1000LL;
            issueLocked(partId, in, "hub");
        }
    }
    return true;
}

bool Hub::onOutputRefused(const std::string& commandId, const std::string& reason) {
    std::lock_guard<std::mutex> lock(mu_);
    auto it = commands_.find(commandId);
    if (it == commands_.end() || it->second.status != "pending") return false;
    Command& c = it->second;
    const int64_t now = clock_.nowMs();
    c.status = "failed";
    c.reason = "bud_refused_" + reason;
    c.updatedMs = now;
    Part* p = findPart(c.partId);
    if (!p) return true;
    if (Bud* b = findBud(p->budId)) b->lastSeenMs = now;
    if (p->activeCommand == c.id) {
        p->pending = false;
        p->activeCommand.clear();
        p->desired = p->reported ? *p->reported : "off";  // nothing changed on the bud
    }
    logLocked("fault", c.partId, p->name + " refused " + c.requestedState + " (" + reason + ")");
    return true;
}

// Stops the pump if running conditions are no longer safe.
void Hub::enforceSafetyLocked() {
    const int64_t now = clock_.nowMs();
    for (auto& part : parts_) {
        if (part.kind != PartKind::Actor) continue;
        const bool maybeOn = part.desired == "on" || (part.reported && *part.reported == "on");
        if (!maybeOn) continue;
        std::string block = safetyBlockLocked(part);
        if (block.empty()) continue;
        const Bud* bud = findBud(part.budId);
        if (!bud || !bud->online) continue;  // the bud's own failsafe applies
        if (part.desired == "off" && part.pending) continue;  // an off request is already in flight
        CommandInput in;
        in.state = "off";
        in.expiresAtMs = now + watering_.commandTtlSeconds * 1000LL;
        logLocked("safe_state", part.id, "Stopping " + part.name + ": " + block);
        issueLocked(part.id, in, "safety");
    }
}

void Hub::expireCommandsLocked() {
    const int64_t now = clock_.nowMs();
    for (auto& kv : commands_) {
        Command& c = kv.second;
        if (c.status != "pending" || c.expiresMs > now) continue;
        c.status = "expired";
        c.reason = "not_confirmed_in_time";
        c.updatedMs = now;
        Part* p = findPart(c.partId);
        if (p && p->activeCommand == c.id) {
            p->pending = false;
            p->activeCommand.clear();
            if (c.requestedState == "on") p->desired = "off";  // the bud will not start an expired run
        }
        logLocked("fault", c.partId, "Command " + c.id + " was not confirmed in time");
    }
}

void Hub::tick() {
    std::lock_guard<std::mutex> lock(mu_);
    const int64_t now = clock_.nowMs();

    expireCommandsLocked();
    applyDemoTankLocked();

    // End timed runs.
    for (auto& part : parts_) {
        if (part.kind != PartKind::Actor || part.runEndsAtMs == 0 || now < part.runEndsAtMs) continue;
        if (part.pending) continue;
        part.runEndsAtMs = 0;
        CommandInput in;
        in.state = "off";
        in.expiresAtMs = now + watering_.commandTtlSeconds * 1000LL;
        CommandResult r = issueLocked(part.id, in, "timer");
        if (!r.ok) logLocked("fault", part.id, "Could not end " + part.name + " run: " + r.message);
    }

    // Retry an unconfirmed stop, if the actor may still be on and nothing is in flight.
    for (auto& part : parts_) {
        if (part.kind != PartKind::Actor || part.pending) continue;
        if (part.desired == "off" && part.reported && *part.reported == "on") {
            const Bud* bud = findBud(part.budId);
            if (!bud || !bud->online) continue;
            CommandInput in;
            in.state = "off";
            in.expiresAtMs = now + watering_.commandTtlSeconds * 1000LL;
            issueLocked(part.id, in, "hub");
        }
    }

    enforceSafetyLocked();

    // Watering action: every interval, water if the soil is dry and it is safe.
    if (now >= nextWateringCheckMs_) {
        while (nextWateringCheckMs_ <= now) nextWateringCheckMs_ += watering_.intervalMs;
        const Part* soil = findPart(watering_.soilPartId);
        Part* pump = findPart(watering_.pumpPartId);
        if (soil && pump) {
            Reading r = readingOf(*soil, findBud(soil->budId), now);
            if (!r.known) {
                logLocked("action_run", pump->id, "Skipped " + watering_.actionId + ": " + soil->name +
                          " is unknown (" + r.reason + ")");
            } else if (r.value >= watering_.dryBelowPercent) {
                logLocked("action_run", pump->id, "Skipped " + watering_.actionId + ": soil is not dry");
            } else {
                CommandInput in;
                in.state = "on";
                in.durationSeconds = watering_.runSeconds;
                in.expiresAtMs = now + watering_.commandTtlSeconds * 1000LL;
                CommandResult res = issueLocked(pump->id, in, watering_.actionId);
                if (!res.ok)
                    logLocked("action_run", pump->id, "Skipped " + watering_.actionId + ": " + res.message);
            }
        }
    }
}

Snapshot Hub::snapshot() const {
    std::lock_guard<std::mutex> lock(mu_);
    Snapshot s;
    s.nowMs = clock_.nowMs();
    s.clockTrusted = s.nowMs >= kMinTrustedClockMs;
    s.info = info_;
    s.buds = buds_;
    s.parts = parts_;
    s.watering = watering_;
    s.nextWateringCheckMs = nextWateringCheckMs_;

    for (const auto& b : buds_) {
        if (!b.online)
            s.faults.push_back({"bud-offline-" + b.id, "warning", b.name + " is offline.", "", b.lastSeenMs});
    }
    if (watering_.demoFixedTank)
        s.faults.push_back({"tank-demo", "warning",
                            "Demo mode: the tank level is not measured. Watch the water level yourself.",
                            watering_.tankPartId, s.nowMs});
    if (const Part* tank = findPart(watering_.tankPartId)) {
        Reading r = readingOf(*tank, findBud(tank->budId), s.nowMs);
        if (!r.known)
            s.faults.push_back({"tank-unknown", "warning", "Tank level is unknown, so watering is blocked.", tank->id, s.nowMs});
        else if (r.value < watering_.tankLowBelowPercent)
            s.faults.push_back({"tank-low", "warning", "Refill the plant tank.", tank->id, s.nowMs});
    }
    return s;
}

std::optional<Command> Hub::getCommand(const std::string& id) const {
    std::lock_guard<std::mutex> lock(mu_);
    auto it = commands_.find(id);
    if (it == commands_.end()) return std::nullopt;
    return it->second;
}

std::vector<ActivityEntry> Hub::activity(size_t limit) const {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<ActivityEntry> out;
    size_t n = std::min(limit, activity_.size());
    for (size_t i = 0; i < n; ++i) out.push_back(activity_[activity_.size() - 1 - i]);  // newest first
    return out;
}

}  // namespace mitty
