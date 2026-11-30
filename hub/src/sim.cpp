#include "sim.hpp"

#include <algorithm>
#include <cmath>

namespace mitty {

void SimulatedBud::sendOutput(const OutputRequest& request) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!online_) return;  // messages to an offline bud are lost
    inbox_.push_back({request, 0});
}

std::string SimulatedBud::apply(const Json& body) {
    std::lock_guard<std::mutex> lock(mu_);
    if (auto v = body.getNumber("tankLevel")) { if (!std::isfinite(*v)) return "tankLevel must be a number."; tank_ = *v; }
    if (auto v = body.getNumber("soilMoisture")) { if (!std::isfinite(*v)) return "soilMoisture must be a number."; soil_ = *v; }
    if (auto v = body.getBool("online")) online_ = *v;
    return "";
}

void SimulatedBud::step(Hub& hub, int64_t nowMs) {
    struct Out { std::string partId, state, commandId; };
    std::vector<Out> reports;
    double soil, tank;
    bool online, wasAnnounced;
    {
        std::lock_guard<std::mutex> lock(mu_);
        const double dt = lastStepMs_ == 0 ? 0 : static_cast<double>(nowMs - lastStepMs_) / 1000.0;
        lastStepMs_ = nowMs;
        online = online_;
        wasAnnounced = announcedOnline_;

        if (!online) {
            inbox_.clear();
            announcedOnline_ = false;
        } else {
            if (!announcedOnline_) { reports.push_back({"plant-pump", pumpOn_ ? "on" : "off", ""}); announcedOnline_ = true; }

            for (auto it = inbox_.begin(); it != inbox_.end();) {
                if (it->dueMs == 0) it->dueMs = nowMs + kConfirmDelayMs;
                if (nowMs < it->dueMs) { ++it; continue; }
                const OutputRequest& r = it->request;
                if (r.expiresAtMs <= nowMs) { it = inbox_.erase(it); continue; }  // too late to start
                if (r.state == "on" && !pumpOn_) { pumpOn_ = true; pumpOnSinceMs_ = nowMs; }
                if (r.state == "off") pumpOn_ = false;
                reports.push_back({r.partId, pumpOn_ ? "on" : "off", r.commandId});
                it = inbox_.erase(it);
            }

            if (pumpOn_ && nowMs - pumpOnSinceMs_ >= kBudMaxRunMs) {
                pumpOn_ = false;
                reports.push_back({"plant-pump", "off", ""});
            }

            if (pumpOn_) { soil_ = std::min(100.0, soil_ + 1.5 * dt); tank_ = std::max(0.0, tank_ - 0.05 * dt); }
            else { soil_ = std::max(0.0, soil_ - 0.02 * dt); }
        }
        soil = soil_;
        tank = tank_;
    }

    if (!online) { if (wasAnnounced) hub.setBudOnline(budId_, false); return; }
    if (!wasAnnounced) hub.setBudOnline(budId_, true);
    hub.onReading("fern-soil", soil);
    hub.onReading("tank", tank);
    for (const auto& r : reports) hub.onOutputReport(r.partId, r.state, r.commandId);
}

}  // namespace mitty
