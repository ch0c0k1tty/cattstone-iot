#pragma once
// A simulated bud for development and tests. It stands in for the real BLE transport.
// The real transport will implement the same BudTransport interface.
#include <deque>
#include <mutex>

#include "api.hpp"
#include "hub.hpp"

namespace mitty {

class SimulatedBud : public BudTransport, public DevControls {
public:
    explicit SimulatedBud(const std::string& budId = "windowsill") : budId_(budId) {}

    // BudTransport: queues the request. The bud applies it in step().
    void sendOutput(const OutputRequest& request) override;

    // DevControls: {"tankLevel": 5, "soilMoisture": 20, "online": false,
    //               "confirmDelayMs": 2000, "dropOutputs": 1}
    // confirmDelayMs delays output reports; dropOutputs loses the next N output requests.
    std::string apply(const Json& body) override;

    // Advance the simulation and talk to the hub. Call about once a second.
    void step(Hub& hub, int64_t nowMs);

private:
    struct Queued { OutputRequest request; int64_t dueMs; };

    const std::string budId_;
    std::mutex mu_;
    std::deque<Queued> inbox_;
    bool online_ = true;
    bool announcedOnline_ = false;
    bool pumpOn_ = false;
    int64_t pumpOnSinceMs_ = 0;
    double soil_ = 25.0;
    double tank_ = 60.0;
    int64_t lastStepMs_ = 0;
    int64_t confirmDelayMs_ = kConfirmDelayMs;
    int dropOutputs_ = 0;

    static constexpr int64_t kConfirmDelayMs = 200;
    static constexpr int64_t kMaxConfirmDelayMs = 60 * 1000;
    static constexpr int64_t kBudMaxRunMs = 30 * 1000;  // the bud's own limit, independent of the hub
};

}  // namespace mitty
