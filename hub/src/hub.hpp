#pragma once
// Hub runtime: state, safety checks, command tracking, history, and the watering action.
// All automation logic lives here. The bud transport only moves messages.
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace mitty {

// ---- Time -------------------------------------------------------------

class Clock {
public:
    virtual ~Clock() = default;
    virtual int64_t nowMs() const = 0;  // milliseconds since the Unix epoch
};

class SystemClock : public Clock {
public:
    int64_t nowMs() const override;
};

std::string formatIso(int64_t epochMs);
std::optional<int64_t> parseIso(const std::string& text);  // "YYYY-MM-DDTHH:MM:SS[.mmm]Z"

// ---- Messages between the hub and a bud transport ----------------------

struct OutputRequest {
    std::string budId;
    std::string partId;
    std::string commandId;
    std::string state;         // "on" or "off"
    int durationSeconds = 0;   // only for "on"
    int64_t expiresAtMs = 0;   // the bud must not start the output after this time
};

class BudTransport {
public:
    virtual ~BudTransport() = default;
    virtual void sendOutput(const OutputRequest& request) = 0;
};

// ---- Model --------------------------------------------------------------

enum class PartKind { Sensor, Actor };

struct Part {
    std::string id, name, budId, partTypeId;
    PartKind kind = PartKind::Sensor;

    // Sensor fields
    std::string property, unit;
    bool everReported = false;
    bool outOfRange = false;
    double value = 0;
    int64_t reportedAtMs = 0;
    int64_t staleAfterMs = 10 * 60 * 1000;

    // Actor fields
    std::string desired = "off";
    std::optional<std::string> reported;  // nullopt means unknown
    bool pending = false;
    std::string safeState = "off";
    int maxRunSeconds = 30;
    int64_t runEndsAtMs = 0;  // 0 means no timed run in progress
    int64_t lastOnAtMs = 0;
    std::string activeCommand;  // command currently awaiting confirmation
};

struct Bud {
    std::string id, name;
    bool online = false;
    int64_t lastSeenMs = 0;
    std::vector<std::string> partIds;
};

struct Reading {
    bool known = false;
    double value = 0;
    std::string reason;   // when unknown: never_reported, offline, stale, out_of_range
    int64_t ageMs = -1;   // -1 when never reported
};

Reading readingOf(const Part& sensor, const Bud* bud, int64_t nowMs);

struct Command {
    std::string id, partId, requestedState, status, reason, source;
    int durationSeconds = 0;
    int64_t createdMs = 0, updatedMs = 0, expiresMs = 0;
};

struct ActivityEntry {
    std::string id, type, partId, message;
    int64_t atMs = 0;
};

struct HistoryPoint {
    int64_t atMs = 0;
    bool known = false;   // sensors: false means the reading was unknown at that time
    double value = 0;     // sensors
    std::string state;    // actors: "on", "off", or empty when unknown
    std::string source;   // actors: "person" or "system"
};

struct Fault {
    std::string id, severity, message, partId;
    int64_t sinceMs = 0;
};

struct WateringConfig {
    std::string actionId = "water-fern";
    std::string buildId = "fern";
    std::string soilPartId = "fern-soil";
    std::string tankPartId = "tank";
    std::string pumpPartId = "plant-pump";
    int64_t intervalMs = 30 * 60 * 1000;
    double dryBelowPercent = 30;
    double tankLowBelowPercent = 15;
    int runSeconds = 10;
    int commandTtlSeconds = 15;
    // DEMO ONLY, for hardware with no tank sensor. The hub makes up the tank level
    // while the bud is online, so it cannot detect an empty tank.
    bool demoFixedTank = false;
    double demoTankPercent = 50;
};

struct HubInfo {
    std::string hubId = "mitty-hub-1";
    std::string name = "Mitty Hub";
    std::string apiVersion = "0.3.0-draft";
    std::string softwareVersion = "0.2.0-mvp";
};

struct Snapshot {
    int64_t nowMs = 0;
    bool clockTrusted = true;
    HubInfo info;
    std::vector<Bud> buds;
    std::vector<Part> parts;
    std::vector<Fault> faults;
    WateringConfig watering;
    int64_t nextWateringCheckMs = 0;
};

// ---- Results -------------------------------------------------------------

struct CommandResult {
    bool ok = false;
    int httpStatus = 500;
    std::string code, message;
    Command command;  // valid when ok
};

struct CommandInput {
    std::string state;
    int durationSeconds = 0;
    int64_t expiresAtMs = 0;
    std::string idempotencyKey;
};

// ---- Hub -------------------------------------------------------------------

class Hub {
public:
    Hub(const Clock& clock, BudTransport& transport, WateringConfig watering = {});

    // Demo household: bud "windowsill" with fern-soil, tank, and plant-pump.
    void loadDemoHousehold();

    // Inputs from buds
    bool onReading(const std::string& partId, double value);
    bool onOutputReport(const std::string& partId, const std::string& state, const std::string& commandId);
    // The bud refused a pending command (a REFUSE frame). Fails the command with
    // reason "bud_refused_<reason>". Returns false if no such command is pending.
    bool onOutputRefused(const std::string& commandId, const std::string& reason);
    bool setBudOnline(const std::string& budId, bool online);

    // Inputs from users (via the API)
    CommandResult submitCommand(const std::string& partId, const CommandInput& input, const std::string& source = "user");

    // Run timers, expiry, safety checks, and the watering action. Call about once a second.
    void tick();

    // Queries
    Snapshot snapshot() const;
    std::optional<Command> getCommand(const std::string& id) const;
    std::vector<ActivityEntry> activity(size_t limit) const;

    // Recent history for one part, oldest first: the newest `limit` points in [fromMs, toMs].
    // Kept in memory only.
    std::vector<HistoryPoint> history(const std::string& partId, int64_t fromMs, int64_t toMs, size_t limit) const;

private:
    CommandResult issueLocked(const std::string& partId, const CommandInput& in, const std::string& source);
    std::string safetyBlockLocked(const Part& pump) const;
    void sendLocked(const Part& pump, const Command& cmd);
    void logLocked(const std::string& type, const std::string& partId, const std::string& message);
    void enforceSafetyLocked();
    void applyDemoTankLocked();
    void expireCommandsLocked();
    void recordSensorLocked(const Part& sensor, bool known);
    void recordActorLocked(const Part& actor, const std::string& state, const std::string& source);
    void failPendingForBudLocked(const std::string& budId, const std::string& reason);
    Part* findPart(const std::string& id);
    const Part* findPart(const std::string& id) const;
    Bud* findBud(const std::string& id);
    const Bud* findBud(const std::string& id) const;
    std::string newId(const char* prefix);

    const Clock& clock_;
    BudTransport& transport_;
    WateringConfig watering_;
    HubInfo info_;

    mutable std::mutex mu_;
    std::vector<Bud> buds_;
    std::vector<Part> parts_;
    std::map<std::string, Command> commands_;
    std::deque<std::string> commandOrder_;
    std::map<std::string, std::string> idempotency_;  // key -> command id
    std::deque<ActivityEntry> activity_;
    std::map<std::string, std::deque<HistoryPoint>> history_;  // lost on restart
    int64_t nextWateringCheckMs_ = 0;
    uint64_t counter_ = 0;

    static constexpr size_t kMaxCommands = 500;
    static constexpr size_t kMaxActivity = 500;
    static constexpr size_t kMaxHistoryPerPart = 3000;
    static constexpr int64_t kHistoryMinIntervalMs = 30 * 1000;
    static constexpr int kMaxCommandSeconds = 60 * 60;
};

}  // namespace mitty
