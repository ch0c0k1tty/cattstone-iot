// Mitty hub MVP. Runs the hub with a simulated bud, a local HTTP API, and the dashboard.
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#include "api.hpp"
#include "hub.hpp"
#include "http.hpp"
#include "sim.hpp"
#include "static_site.hpp"

using namespace mitty;

static std::atomic<bool> g_stop{false};
static void onSignal(int) { g_stop = true; }

static void usage() {
    std::cerr <<
        "Usage: MITTY_TOKEN=<secret, 16+ chars> mitty-hub --sim [options]\n"
        "  --sim                          use the simulated bud (the BLE transport is not built yet)\n"
        "  --static-dir <path>            serve the built dashboard (the dashboard's dist folder)\n"
        "  --dev                          enable POST /dev/sim for changing simulated readings\n"
        "  --data-dir <path>              keep automations in <path>/automations.json\n"
        "  --port <n>                     default 8080\n"
        "  --bind <ipv4>                  default 127.0.0.1 (this computer only)\n"
        "  --watering-interval-seconds <n> default 1800\n"
        "  --demo-fixed-tank              DEMO ONLY: fake the tank level (no dry-run protection)\n";
}

static bool isApiPath(const std::string& p) {
    return p == "/health" || p == "/api" || p == "/dev" || p.rfind("/api/", 0) == 0 || p.rfind("/dev/", 0) == 0;
}

int main(int argc, char** argv) {
    bool sim = false, dev = false, demoFixedTank = false;
    int port = 8080;
    std::string bind = "127.0.0.1";
    std::string staticDir;
    std::string dataDir;
    int64_t intervalSeconds = 1800;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](const char* name) -> const char* {
            if (i + 1 >= argc) { std::cerr << name << " needs a value\n"; usage(); std::exit(2); }
            return argv[++i];
        };
        if (a == "--sim") sim = true;
        else if (a == "--dev") dev = true;
        else if (a == "--demo-fixed-tank") demoFixedTank = true;
        else if (a == "--port") port = std::atoi(next("--port"));
        else if (a == "--bind") bind = next("--bind");
        else if (a == "--static-dir") staticDir = next("--static-dir");
        else if (a == "--data-dir") dataDir = next("--data-dir");
        else if (a == "--watering-interval-seconds") intervalSeconds = std::atoll(next("--watering-interval-seconds"));
        else if (a == "--help" || a == "-h") { usage(); return 0; }
        else { std::cerr << "Unknown option: " << a << "\n"; usage(); return 2; }
    }

    const char* tokenEnv = std::getenv("MITTY_TOKEN");
    if (!tokenEnv || std::string(tokenEnv).size() < 16) {
        std::cerr << "Set MITTY_TOKEN to a secret of at least 16 characters.\n";
        return 2;
    }
    if (!sim) { std::cerr << "The BLE transport is not implemented yet. Run with --sim.\n"; usage(); return 2; }
    if (dev && bind != "127.0.0.1") { std::cerr << "--dev is only allowed when bound to 127.0.0.1.\n"; return 2; }
    if (port < 0 || port > 65535 || intervalSeconds < 1) { std::cerr << "Invalid port or interval.\n"; return 2; }

    std::unique_ptr<StaticSite> site;
    if (!staticDir.empty()) {
        site = std::make_unique<StaticSite>(staticDir);
        if (!site->ok()) { std::cerr << site->error() << "\n"; return 2; }
    }

    SystemClock clock;
    SimulatedBud bud("windowsill");
    WateringConfig watering;
    watering.intervalMs = intervalSeconds * 1000;
    watering.demoFixedTank = demoFixedTank;
    if (demoFixedTank)
        std::cerr << "WARNING: --demo-fixed-tank is on. The tank level is not measured, so the hub cannot\n"
                     "stop the pump running dry. This includes automatic watering. Watch the water.\n";
    Hub hub(clock, bud, watering);
    hub.loadDemoHousehold();

    AutomationStore automations(dataDir);
    const std::string automationsNote = automations.load();
    if (!automationsNote.empty()) std::cerr << automationsNote << "\n";

    Api api(hub, tokenEnv, dev ? static_cast<DevControls*>(&bud) : nullptr, &automations);
    HttpServer server;
    std::string error;
    auto handler = [&api, &site](const HttpRequest& r) {
        if (site && !isApiPath(r.path)) return site->handle(r);
        return api.handle(r);
    };
    if (!server.start(bind, port, handler, error)) {
        std::cerr << "Could not start the server: " << error << "\n";
        return 1;
    }

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    std::cout << "Mitty hub listening on http://" << bind << ":" << server.port()
              << " (simulated bud" << (dev ? ", dev controls on" : "")
              << (site ? ", dashboard on" : ", no dashboard") << ")" << std::endl;

    while (!g_stop) {
        bud.step(hub, clock.nowMs());
        hub.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    std::cout << "Shutting down." << std::endl;
    server.stop();
    return 0;
}
