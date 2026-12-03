// Self-contained tests: no test framework needed. Run with ./hub-tests
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>

#include <sys/resource.h>

#include "api.hpp"
#include "automations.hpp"
#include "hub.hpp"
#include "json.hpp"
#include "rule_check.hpp"
#include "sim.hpp"
#include "static_site.hpp"

using namespace mitty;

static int g_failures = 0;
static int g_checks = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) { ++g_failures; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

struct ManualClock : Clock {
    int64_t t;
    explicit ManualClock(int64_t start) : t(start) {}
    int64_t nowMs() const override { return t; }
};

struct FakeTransport : BudTransport {
    std::vector<OutputRequest> sent;
    void sendOutput(const OutputRequest& r) override { sent.push_back(r); }
};

struct Rig {
    ManualClock clock{1800000000000LL};  // January 2027
    FakeTransport tx;
    Hub hub;
    explicit Rig(WateringConfig c = {}) : hub(clock, tx, c) { hub.loadDemoHousehold(); }

    void up(double soil = 25, double tank = 60) {
        hub.setBudOnline("windowsill", true);
        hub.onOutputReport("plant-pump", "off", "");
        refresh(soil, tank);
    }
    void refresh(double soil = 25, double tank = 60) {
        hub.onReading("fern-soil", soil);
        hub.onReading("tank", tank);
    }
    void advance(int64_t ms) { clock.t += ms; }
    Part part(const std::string& id) {
        for (auto& p : hub.snapshot().parts) if (p.id == id) return p;
        return {};
    }
    CommandResult on(int seconds = 10, int ttl = 15, const std::string& key = "") {
        CommandInput in;
        in.state = "on"; in.durationSeconds = seconds;
        in.expiresAtMs = clock.t + ttl * 1000LL; in.idempotencyKey = key;
        return hub.submitCommand("plant-pump", in);
    }
    bool activityMentions(const std::string& text) {
        for (const auto& e : hub.activity(500)) if (e.message.find(text) != std::string::npos) return true;
        return false;
    }
};

static void test(const char* name, const std::function<void()>& fn) {
    int before = g_failures;
    fn();
    std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", name);
}

static HttpRequest authedGet(const std::string& path, const std::string& query = "") {
    HttpRequest r; r.method = "GET"; r.path = path; r.query = query;
    r.headers["authorization"] = "Bearer secret-token-1234";
    return r;
}

static std::vector<RulePart> demoRuleParts() {
    return {{"fern-soil", true, "%", "", 0, "Fern soil"}, {"tank", true, "%", "", 0, "Tank"},
            {"plant-pump", false, "", "off", 30, "Plant pump"}};
}

// An automation "water-fern" holding the given rules (comma-separated JSON objects).
static Json automationWith(const std::string& rules) {
    return *Json::parse(R"({"id":"water-fern","name":"Water fern","rules":[)" + rules + "]}");
}

static const char* kExampleRules =
    R"({"id":"r1","kind":"when","trigger":{"every":"30m"},"onlyIf":{"reading":"fern-soil","below":30},)"
    R"("do":[{"part":"plant-pump","value":"on","for":"10s"}]},)"
    R"({"id":"r2","kind":"never","part":"plant-pump","value":"on","while":{"reading":"tank","below":15}},)"
    R"({"id":"r3","kind":"alert","message":"Refill the plant tank","while":{"reading":"tank","below":15}})";

// The rule id of the first problem in an automation holding one rule, or "ok" when there is none.
static std::string problemIn(const std::string& rules, const Json* stored = nullptr) {
    auto p = checkAutomation(automationWith(rules), demoRuleParts(), stored);
    if (!p) return "ok";
    if (p->message.empty()) return "(no message)";
    return p->ruleId;
}

static std::string whenRule(const std::string& trigger, const std::string& command) {
    return R"({"id":"r1","kind":"when","trigger":)" + trigger + R"(,"do":[)" + command + "]}";
}
static std::string pumpCommand(const std::string& value, const std::string& forPart = "") {
    return R"({"part":"plant-pump","value":")" + value + "\"" + forPart + "}";
}

static Json namedAutomation(const std::string& id, const std::string& name) {
    return *Json::parse(R"({"id":")" + id + R"(","name":")" + name + R"(","rules":[]})");
}

// A fresh, empty folder for one store test. Removed by the test when it ends.
static std::filesystem::path freshStoreFolder() {
    auto folder = std::filesystem::temp_directory_path() / "mitty-automations-test";
    std::filesystem::remove_all(folder);
    return folder;
}

static std::vector<std::string> storedNames(const AutomationStore& store) {
    std::vector<std::string> names;
    const Json document = store.document();
    for (const auto& a : document.get("automations")->items()) names.push_back(*a.getString("name"));
    return names;
}

static HttpRequest authed(const std::string& method, const std::string& path, const std::string& body = "",
                          const std::map<std::string, std::string>& headers = {}) {
    HttpRequest r = authedGet(path);
    r.method = method;
    r.body = body;
    if (!body.empty()) r.headers["content-type"] = "application/json";
    for (const auto& [key, value] : headers) r.headers[key] = value;
    return r;
}

int main() {
    test("demo tank value is opt-in, labeled, and needs an online bud", [] {
        Rig normal;
        normal.hub.setBudOnline("windowsill", true);
        CHECK(!normal.on().ok);  // no tank reading, so the pump stays blocked

        WateringConfig c;
        c.demoFixedTank = true;
        Rig r(c);
        CHECK(!r.on().ok);  // bud offline
        r.hub.setBudOnline("windowsill", true);
        CHECK(r.part("tank").value == 50);
        CHECK(r.part("tank").name.find("demo") != std::string::npos);
        r.hub.onReading("tank", 5);  // ignored in demo mode
        CHECK(r.part("tank").value == 50);
        r.advance(11 * 60 * 1000);
        r.hub.tick();
        Snapshot s = r.hub.snapshot();
        CHECK(readingOf(r.part("tank"), &s.buds[0], s.nowMs).known);
        bool warned = false;
        for (const auto& f : s.faults) if (f.id == "tank-demo") warned = true;
        CHECK(warned);
        CHECK(r.on().ok);
        r.hub.setBudOnline("windowsill", false);
        s = r.hub.snapshot();
        CHECK(!readingOf(r.part("tank"), &s.buds[0], s.nowMs).known);
    });

    test("readings are unknown until a bud reports", [] {
        Rig r;
        Reading x = readingOf(r.part("fern-soil"), nullptr, r.clock.t);
        CHECK(!x.known);
        CHECK(x.reason == "never_reported");
    });

    test("stale readings become unknown, not zero", [] {
        Rig r; r.up(40, 60);
        Snapshot s = r.hub.snapshot();
        CHECK(readingOf(s.parts[0], &s.buds[0], s.nowMs).known);
        r.advance(11 * 60 * 1000);
        s = r.hub.snapshot();
        Reading x = readingOf(s.parts[0], &s.buds[0], s.nowMs);
        CHECK(!x.known);
        CHECK(x.reason == "stale");
    });

    test("out-of-range readings are unknown", [] {
        Rig r; r.up();
        r.hub.onReading("fern-soil", 150);
        Snapshot s = r.hub.snapshot();
        Reading x = readingOf(s.parts[0], &s.buds[0], s.nowMs);
        CHECK(!x.known);
        CHECK(x.reason == "out_of_range");
    });

    test("manual command is pending until the bud confirms", [] {
        Rig r; r.up();
        CommandResult c = r.on();
        CHECK(c.ok);
        CHECK(c.command.status == "pending");
        CHECK(r.tx.sent.size() == 1);
        CHECK(r.tx.sent[0].state == "on");
        CHECK(r.tx.sent[0].durationSeconds == 10);
        Part p = r.part("plant-pump");
        CHECK(p.desired == "on");
        CHECK(p.reported && *p.reported == "off");
        CHECK(p.pending);
        r.hub.onOutputReport("plant-pump", "on", c.command.id);
        CHECK(r.hub.getCommand(c.command.id)->status == "applied");
        p = r.part("plant-pump");
        CHECK(p.reported && *p.reported == "on");
        CHECK(!p.pending);
    });

    test("a command that bud reports differently fails", [] {
        Rig r; r.up();
        CommandResult c = r.on();
        r.hub.onOutputReport("plant-pump", "off", c.command.id);
        CHECK(r.hub.getCommand(c.command.id)->status == "failed");
    });

    test("a command the bud refuses fails and clears pending", [] {
        Rig r; r.up();
        CommandResult c = r.on();
        CHECK(r.hub.onOutputRefused(c.command.id, "blocked_by_safeguard"));
        CHECK(r.hub.getCommand(c.command.id)->status == "failed");
        CHECK(r.hub.getCommand(c.command.id)->reason == "bud_refused_blocked_by_safeguard");
        Part p = r.part("plant-pump");
        CHECK(!p.pending);
        CHECK(p.desired == "off");
        CHECK(r.activityMentions("refused on"));
        CHECK(!r.hub.onOutputRefused(c.command.id, "malformed"));  // already failed
        CHECK(!r.hub.onOutputRefused("no-such-command", "malformed"));
        CHECK(r.on().ok);  // the pump can be asked again
    });

    test("manual command is blocked when the tank is low", [] {
        Rig r; r.up(25, 10);
        CommandResult c = r.on();
        CHECK(!c.ok);
        CHECK(c.httpStatus == 409);
        CHECK(c.code == "safety_limit");
        CHECK(r.tx.sent.empty());
    });

    test("manual command is blocked when the tank reading is unknown", [] {
        Rig r; r.up();
        r.advance(11 * 60 * 1000);
        r.hub.onReading("fern-soil", 25);  // only the soil reports
        CommandResult c = r.on();
        CHECK(!c.ok);
        CHECK(c.code == "safety_limit");
    });

    test("duration limits are enforced", [] {
        Rig r; r.up();
        CHECK(r.on(0).code == "invalid_duration");
        CHECK(r.on(31).code == "invalid_duration");
        CHECK(r.on(30).ok);
    });

    test("expired and far-future expiries are rejected", [] {
        Rig r; r.up();
        CommandInput in; in.state = "on"; in.durationSeconds = 5;
        in.expiresAtMs = r.clock.t - 1;
        CHECK(r.hub.submitCommand("plant-pump", in).code == "expired_command");
        in.expiresAtMs = r.clock.t + 3600 * 1000LL;
        CHECK(r.hub.submitCommand("plant-pump", in).code == "expiry_too_far");
    });

    test("offline bud rejects commands and actor state becomes unknown", [] {
        Rig r; r.up();
        r.hub.setBudOnline("windowsill", false);
        CommandResult c = r.on();
        CHECK(!c.ok);
        CHECK(c.httpStatus == 503);
        CHECK(!r.part("plant-pump").reported.has_value());
    });

    test("reconnected bud reports fresh readings and known actor state", [] {
        Rig r; r.up(25, 60);
        r.hub.setBudOnline("windowsill", false);
        Snapshot s = r.hub.snapshot();
        CHECK(!readingOf(s.parts[0], &s.buds[0], s.nowMs).known);
        CHECK(!r.part("plant-pump").reported.has_value());
        r.advance(1000);
        r.up(40, 70);
        s = r.hub.snapshot();
        Reading x = readingOf(s.parts[0], &s.buds[0], s.nowMs);
        CHECK(x.known);
        CHECK(x.value == 40);
        CHECK(r.part("plant-pump").reported.has_value());
        CHECK(r.on().ok);
    });

    test("simulated bud delays confirmations when asked", [] {
        ManualClock clock{1800000000000LL};
        SimulatedBud bud("windowsill");
        Hub hub(clock, bud, WateringConfig{});
        hub.loadDemoHousehold();
        bud.step(hub, clock.t);
        CHECK(bud.apply(*Json::parse("{\"confirmDelayMs\": 3000}")).empty());
        CommandInput in; in.state = "on"; in.durationSeconds = 10; in.expiresAtMs = clock.t + 15000;
        CommandResult c = hub.submitCommand("plant-pump", in);
        CHECK(c.ok);
        clock.t += 1000; bud.step(hub, clock.t);   // delivered, waiting 3 s
        clock.t += 1000; bud.step(hub, clock.t);
        CHECK(hub.getCommand(c.command.id)->status == "pending");
        clock.t += 3000; bud.step(hub, clock.t);
        CHECK(hub.getCommand(c.command.id)->status == "applied");
    });

    test("simulated bud can drop output requests", [] {
        ManualClock clock{1800000000000LL};
        SimulatedBud bud("windowsill");
        Hub hub(clock, bud, WateringConfig{});
        hub.loadDemoHousehold();
        bud.step(hub, clock.t);
        CHECK(bud.apply(*Json::parse("{\"dropOutputs\": 1}")).empty());
        CommandInput in; in.state = "on"; in.durationSeconds = 10; in.expiresAtMs = clock.t + 5000;
        CommandResult c = hub.submitCommand("plant-pump", in);
        for (int i = 0; i < 6; ++i) { clock.t += 1000; bud.step(hub, clock.t); hub.tick(); }
        CHECK(hub.getCommand(c.command.id)->status == "expired");
        CHECK(!bud.apply(*Json::parse("{\"confirmDelayMs\": -1}")).empty());
        CHECK(!bud.apply(*Json::parse("{\"dropOutputs\": 1000}")).empty());
    });

    test("pending commands fail when the bud goes offline", [] {
        Rig r; r.up();
        CommandResult c = r.on();
        r.hub.setBudOnline("windowsill", false);
        CHECK(r.hub.getCommand(c.command.id)->status == "failed");
        CHECK(r.hub.getCommand(c.command.id)->reason == "bud_offline");
    });

    test("unconfirmed commands expire and desired state returns to off", [] {
        Rig r; r.up();
        CommandResult c = r.on(10, 5);
        r.advance(6000);
        r.hub.tick();
        CHECK(r.hub.getCommand(c.command.id)->status == "expired");
        Part p = r.part("plant-pump");
        CHECK(p.desired == "off");
        CHECK(!p.pending);
    });

    test("a second on request is rejected while the first is pending", [] {
        Rig r; r.up();
        CHECK(r.on().ok);
        CommandResult second = r.on();
        CHECK(!second.ok);
        CHECK(second.code == "actor_busy");
    });

    test("idempotency key returns the same command", [] {
        Rig r; r.up();
        CommandResult a = r.on(10, 15, "key-1");
        CommandResult b = r.on(10, 15, "key-1");
        CHECK(a.ok && b.ok);
        CHECK(a.command.id == b.command.id);
        CHECK(r.tx.sent.size() == 1);
    });

    test("timed run ends and the hub sends off", [] {
        Rig r; r.up();
        CommandResult c = r.on(10);
        r.hub.onOutputReport("plant-pump", "on", c.command.id);
        r.advance(9000); r.refresh(); r.hub.tick();
        CHECK(r.tx.sent.size() == 1);
        r.advance(1500); r.refresh(); r.hub.tick();
        CHECK(r.tx.sent.size() == 2);
        CHECK(r.tx.sent[1].state == "off");
        r.hub.onOutputReport("plant-pump", "off", r.tx.sent[1].commandId);
        Part p = r.part("plant-pump");
        CHECK(p.desired == "off");
        CHECK(p.reported && *p.reported == "off");
    });

    test("tank dropping during a run stops the pump immediately", [] {
        Rig r; r.up();
        CommandResult c = r.on(20);
        r.hub.onOutputReport("plant-pump", "on", c.command.id);
        r.hub.onReading("tank", 5);
        CHECK(r.tx.sent.size() == 2);
        CHECK(r.tx.sent[1].state == "off");
        CHECK(r.activityMentions("tank is low"));
    });

    test("tank going unknown during a run stops the pump", [] {
        Rig r; r.up();
        CommandResult c = r.on(30, 15);
        r.hub.onOutputReport("plant-pump", "on", c.command.id);
        r.advance(11 * 60 * 1000);
        r.hub.onReading("fern-soil", 25);
        r.hub.tick();
        CHECK(r.tx.sent.size() >= 2);
        CHECK(r.tx.sent.back().state == "off");
    });

    test("watering action runs when soil is dry and the tank is okay", [] {
        Rig r; r.up(25, 60);
        r.advance(29 * 60 * 1000); r.refresh(25, 60); r.hub.tick();
        CHECK(r.tx.sent.empty());
        r.advance(60 * 1000); r.refresh(25, 60); r.hub.tick();
        CHECK(r.tx.sent.size() == 1);
        CHECK(r.tx.sent[0].state == "on");
        CHECK(r.tx.sent[0].durationSeconds == 10);
    });

    test("watering action skips when soil is wet", [] {
        Rig r; r.up(55, 60);
        r.advance(30 * 60 * 1000); r.refresh(55, 60); r.hub.tick();
        CHECK(r.tx.sent.empty());
        CHECK(r.activityMentions("not dry"));
    });

    test("watering action does not start when soil is unknown", [] {
        Rig r; r.up(25, 60);
        r.advance(31 * 60 * 1000);
        r.hub.onReading("tank", 60);  // soil is stale
        r.hub.tick();
        CHECK(r.tx.sent.empty());
        CHECK(r.activityMentions("unknown"));
    });

    test("watering action does not start when the tank is low", [] {
        Rig r; r.up(25, 60);
        r.advance(30 * 60 * 1000); r.refresh(25, 10); r.hub.tick();
        CHECK(r.tx.sent.empty());
        CHECK(r.activityMentions("tank is low"));
    });

    test("unrequested pump-on is stopped by the hub", [] {
        Rig r; r.up();
        r.hub.onOutputReport("plant-pump", "on", "");
        CHECK(r.tx.sent.size() == 1);
        CHECK(r.tx.sent[0].state == "off");
    });

    test("bud turning off on its own updates desired state", [] {
        Rig r; r.up();
        CommandResult c = r.on(20);
        r.hub.onOutputReport("plant-pump", "on", c.command.id);
        r.hub.onOutputReport("plant-pump", "off", "");
        CHECK(r.part("plant-pump").desired == "off");
        CHECK(r.activityMentions("on its own"));
    });

    test("a fresh hub starts with unknown readings and no run in progress", [] {
        Rig r;
        Part pump = r.part("plant-pump");
        CHECK(pump.desired == "off");
        CHECK(pump.runEndsAtMs == 0);
        CHECK(!pump.reported.has_value());
        CHECK(!readingOf(r.part("tank"), nullptr, r.clock.t).known);
    });

    test("sensors cannot be commanded and unknown parts return 404", [] {
        Rig r; r.up();
        CommandInput in; in.state = "on"; in.durationSeconds = 5; in.expiresAtMs = r.clock.t + 5000;
        CHECK(r.hub.submitCommand("tank", in).code == "not_actor");
        CHECK(r.hub.submitCommand("nope", in).httpStatus == 404);
    });

    test("sensor history is stored at most every 30 seconds and shows unknown gaps", [] {
        Rig r; r.up(40, 60);
        r.advance(5000);  r.refresh(41, 60);
        r.advance(30000); r.refresh(42, 60);
        auto h = r.hub.history("fern-soil", 0, r.clock.t, 100);
        CHECK(h.size() == 2);
        CHECK(h[0].known && h[0].value == 40);
        CHECK(h[1].value == 42);
        r.hub.setBudOnline("windowsill", false);
        h = r.hub.history("fern-soil", 0, r.clock.t, 100);
        CHECK(h.size() == 3);
        CHECK(!h.back().known);
        auto last2 = r.hub.history("fern-soil", 0, r.clock.t, 2);
        CHECK(last2.size() == 2 && !last2.back().known);
    });

    test("actor history records who caused each change", [] {
        Rig r; r.up();
        CommandResult c = r.on(10);
        r.hub.onOutputReport("plant-pump", "on", c.command.id);
        r.advance(11000); r.refresh(); r.hub.tick();
        r.hub.onOutputReport("plant-pump", "off", r.tx.sent.back().commandId);
        auto h = r.hub.history("plant-pump", 0, r.clock.t, 100);
        CHECK(h.size() == 3);
        CHECK(h[0].state == "off");
        CHECK(h[1].state == "on" && h[1].source == "person");
        CHECK(h[2].state == "off" && h[2].source == "system");
        r.hub.setBudOnline("windowsill", false);
        CHECK(r.hub.history("plant-pump", 0, r.clock.t, 100).back().state.empty());
    });

    test("ISO dates round trip", [] {
        int64_t t = 1800000123456LL;
        auto parsed = parseIso(formatIso(t));
        CHECK(parsed && *parsed == t);
        CHECK(!parseIso("not a date"));
        CHECK(!parseIso("2027-01-15T00:00:00+02:00"));
        CHECK(parseIso("2027-01-15T00:00:00Z").has_value());
    });

    test("JSON parses, escapes, and rejects bad input", [] {
        auto j = Json::parse(R"({"a":1,"b":"x\"y\n","c":[true,null,2.5],"d":{"e":false}})");
        CHECK(j.has_value());
        CHECK(j->getNumber("a") == 1);
        CHECK(*j->getString("b") == "x\"y\n");
        CHECK(Json::parse(j->dump()).has_value());
        CHECK(!Json::parse("{\"a\":}"));
        CHECK(!Json::parse("{\"a\":1} extra"));
        CHECK(!Json::parse(""));
        CHECK(!Json::parse(std::string(40, '[')));
        Json o = Json::object();
        o.set("v", nullptr).set("n", 3).set("f", 1.5);
        CHECK(o.dump() == R"({"v":null,"n":3,"f":1.5})");
    });

    test("API requires authentication except /health", [] {
        Rig r; r.up();
        Api api(r.hub, "secret-token-1234");
        HttpRequest req; req.method = "GET"; req.path = "/health";
        CHECK(api.handle(req).status == 200);
        req.path = "/api/v1/space";
        CHECK(api.handle(req).status == 401);
        req.headers["authorization"] = "Bearer wrong";
        CHECK(api.handle(req).status == 401);
        req.headers["authorization"] = "Bearer secret-token-1234";
        HttpResponse ok = api.handle(req);
        CHECK(ok.status == 200);
        auto j = Json::parse(ok.body);
        CHECK(j && j->get("parts") && j->get("buds") && j->get("faults"));
    });

    test("API returns unknown readings as null", [] {
        Rig r;
        Api api(r.hub, "secret-token-1234");
        HttpResponse res = api.handle(authedGet("/api/v1/parts/tank"));
        CHECK(res.status == 200);
        CHECK(res.body.find("\"quality\":\"unknown\"") != std::string::npos);
        CHECK(res.body.find("\"value\":null") != std::string::npos);
        CHECK(res.body.find("never_reported") != std::string::npos);
    });

    test("API history endpoints", [] {
        Rig r; r.up(40, 60);
        Api api(r.hub, "secret-token-1234");
        HttpResponse res = api.handle(authedGet("/api/v1/parts/fern-soil/readings"));
        CHECK(res.status == 200);
        auto j = Json::parse(res.body);
        CHECK(j && j->get("points") && j->get("points")->items().size() == 1);
        CHECK(j->getString("unit") == "%");
        CHECK(api.handle(authedGet("/api/v1/parts/plant-pump/readings")).status == 400);
        CHECK(api.handle(authedGet("/api/v1/parts/fern-soil/state-history")).status == 400);
        CHECK(api.handle(authedGet("/api/v1/parts/plant-pump/state-history")).status == 200);
        CHECK(api.handle(authedGet("/api/v1/parts/nope/readings")).status == 404);
        CHECK(api.handle(authedGet("/api/v1/parts/fern-soil/readings", "limit=0")).status == 400);
        CHECK(api.handle(authedGet("/api/v1/parts/fern-soil/readings", "from=yesterday")).status == 400);
        CHECK(api.handle(authedGet("/api/v1/parts/fern-soil/readings", "resolution=hour")).status == 400);
    });

    test("API command validation and responses", [] {
        Rig r; r.up();
        Api api(r.hub, "secret-token-1234");
        HttpRequest req; req.method = "POST"; req.path = "/api/v1/parts/plant-pump/commands";
        req.headers["authorization"] = "Bearer secret-token-1234";
        req.body = "{}";
        CHECK(api.handle(req).status == 415);
        req.headers["content-type"] = "application/json";
        CHECK(api.handle(req).status == 400);
        req.body = "not json";
        CHECK(api.handle(req).status == 400);
        std::string exp = formatIso(r.clock.t + 10000);
        req.body = "{\"state\":\"on\",\"durationSeconds\":2.5,\"expiresAt\":\"" + exp + "\"}";
        CHECK(api.handle(req).status == 400);
        req.body = "{\"state\":\"on\",\"durationSeconds\":10,\"expiresAt\":\"" + exp + "\"}";
        HttpResponse ok = api.handle(req);
        CHECK(ok.status == 202);
        auto j = Json::parse(ok.body);
        CHECK(j && j->getString("status") == "pending");
        CHECK(api.handle(authedGet("/api/v1/commands/" + *j->getString("id"))).status == 200);
        CHECK(api.handle(authedGet("/api/v1/commands/missing")).status == 404);
        CHECK(api.handle(authedGet("/api/v1/unknown")).status == 404);
        HttpRequest bad; bad.method = "DELETE"; bad.path = "/api/v1/parts";
        bad.headers["authorization"] = "Bearer secret-token-1234";
        CHECK(api.handle(bad).status == 405);
    });

    test("dev endpoint is not available unless enabled", [] {
        Rig r;
        Api api(r.hub, "secret-token-1234");
        HttpRequest req; req.method = "POST"; req.path = "/dev/sim"; req.body = "{}";
        req.headers["authorization"] = "Bearer secret-token-1234";
        CHECK(api.handle(req).status == 404);
    });

    test("static site serves files, falls back to index.html, and blocks escapes", [] {
        namespace fs = std::filesystem;
        fs::path root = fs::temp_directory_path() / "mitty-static-test";
        fs::remove_all(root);
        fs::create_directories(root / "assets");
        fs::create_directories(fs::temp_directory_path() / "mitty-static-secret");
        std::ofstream(root / "index.html") << "<html>hi</html>";
        std::ofstream(root / "assets" / "app-abc123.js") << "console.log(1)";
        std::ofstream(fs::temp_directory_path() / "mitty-static-secret" / "secret.txt") << "secret";
        std::error_code ec;
        fs::create_symlink(fs::temp_directory_path() / "mitty-static-secret", root / "link", ec);

        StaticSite site(root.string());
        CHECK(site.ok());
        HttpRequest req; req.method = "GET"; req.path = "/";
        HttpResponse res = site.handle(req);
        CHECK(res.status == 200 && res.body == "<html>hi</html>");
        CHECK(res.contentType.find("text/html") == 0);
        CHECK(res.headers["Cache-Control"] == "no-cache");
        CHECK(res.headers.count("Content-Security-Policy") == 1);

        req.path = "/assets/app-abc123.js";
        res = site.handle(req);
        CHECK(res.status == 200);
        CHECK(res.contentType.find("text/javascript") == 0);
        CHECK(res.headers["Cache-Control"].find("immutable") != std::string::npos);

        req.path = "/some/route";
        CHECK(site.handle(req).body == "<html>hi</html>");
        req.path = "/missing.js";
        CHECK(site.handle(req).status == 404);
        req.path = "/../mitty-static-secret/secret.txt";
        CHECK(site.handle(req).status == 400);
        req.path = "/assets/../../mitty-static-secret/secret.txt";
        CHECK(site.handle(req).status == 400);
        req.path = "/link/secret.txt";
        CHECK(site.handle(req).status != 200);
        req.method = "POST"; req.path = "/";
        CHECK(site.handle(req).status == 405);

        StaticSite missing((root / "nope").string());
        CHECK(!missing.ok());
        fs::remove_all(root);
        fs::remove_all(fs::temp_directory_path() / "mitty-static-secret");
    });

    test("checker accepts the format's example", [] {
        CHECK(problemIn(kExampleRules) == "ok");
    });

    test("checker rejects shape problems", [] {
        const std::string pumpOn = pumpCommand("on", R"(,"for":"10s")");
        CHECK(problemIn(R"({"id":"r1","kind":"keep","part":"plant-pump","value":"off","colour":"red"})") == "r1");
        CHECK(problemIn(R"({"id":"r1","kind":"alert","message":"Hi"})") == "r1");
        CHECK(problemIn(R"({"id":"r1","kind":"keep","part":"plant-pump","value":"off","while":{"reading":"tank","below":15,"above":20}})") == "r1");
        CHECK(problemIn(R"({"id":"r1","kind":"keep","part":"plant-pump","value":"off","while":{"reading":"tank"}})") == "r1");
        for (const char* d : {"0m", "01m", "1.5m", "10"})
            CHECK(problemIn(whenRule(std::string(R"({"every":")") + d + "\"}", pumpOn)) == "r1");
        for (const char* t : {"24:00", "7:00"})
            CHECK(problemIn(whenRule(std::string(R"({"at":")") + t + "\"}", pumpOn)) == "r1");
        CHECK(problemIn(whenRule(R"({"at":"07:00"})", pumpOn)) == "ok");
        CHECK(problemIn(R"({"id":"r1","kind":"when","trigger":{"every":"30m"},"do":[]})") == "r1");
        CHECK(problemIn(R"({"id":"r1","kind":"sometimes"})") == "r1");
        CHECK(problemIn(R"({"id":"r1","kind":"keep","part":"plant-pump","value":"off"},)"
                        R"({"id":"r1","kind":"keep","part":"plant-pump","value":"off"})") == "r1");
        CHECK(problemIn(R"({"id":"R1","kind":"keep","part":"plant-pump","value":"off"})") == "R1");

        auto parts = demoRuleParts();
        auto badId = Json::parse(R"({"id":"Water Fern","name":"Water fern","rules":[]})");
        auto p = checkAutomation(*badId, parts, nullptr);
        CHECK(p && p->ruleId.empty() && !p->message.empty());
        auto extra = Json::parse(R"({"id":"water-fern","name":"Water fern","rules":[],"colour":"red"})");
        p = checkAutomation(*extra, parts, nullptr);
        CHECK(p && p->ruleId.empty());
        auto noName = Json::parse(R"({"id":"water-fern","rules":[]})");
        p = checkAutomation(*noName, parts, nullptr);
        CHECK(p && p->ruleId.empty());
    });

    test("checker rejects what the hub's parts do not allow", [] {
        CHECK(problemIn(R"({"id":"r1","kind":"alert","message":"Hi","while":{"reading":"plant-pump","below":1}})") == "r1");
        CHECK(problemIn(whenRule(R"({"every":"30m"})", R"({"part":"tank","value":"off"})")) == "r1");
        CHECK(problemIn(whenRule(R"({"every":"30m"})", R"({"part":"lamp","value":"off"})")) == "r1");
        CHECK(problemIn(whenRule(R"({"every":"30m"})", pumpCommand("open"))) == "r1");
        CHECK(problemIn(R"({"id":"r1","kind":"alert","message":"Hi","while":{"reading":"tank","below":101}})") == "r1");
    });

    test("checker rejects rules the hub could not carry out", [] {
        const std::string every = R"({"every":"30m"})";
        CHECK(problemIn(whenRule(every, pumpCommand("on"))) == "r1");
        CHECK(problemIn(whenRule(every, pumpCommand("on", R"(,"for":"31s")"))) == "r1");
        CHECK(problemIn(whenRule(every, pumpCommand("on", R"(,"for":"1m")"))) == "r1");
        CHECK(problemIn(R"({"id":"r1","kind":"keep","part":"plant-pump","value":"on"})") == "r1");
        CHECK(problemIn(R"({"id":"r1","kind":"never","part":"plant-pump","value":"off"})") == "r1");
        CHECK(problemIn(whenRule(every, pumpCommand("on", R"(,"for":"2562047788015216h")"))) == "r1");
        CHECK(problemIn(whenRule(every, pumpCommand("on", R"(,"for":"99999999999999999999s")"))) == "r1");

        CHECK(problemIn(whenRule(every, pumpCommand("on", R"(,"for":"30s")"))) == "ok");
        CHECK(problemIn(whenRule(every, pumpCommand("off"))) == "ok");
        CHECK(problemIn(R"({"id":"r1","kind":"keep","part":"plant-pump","value":"off"})") == "ok");
        CHECK(problemIn(R"({"id":"r1","kind":"never","part":"plant-pump","value":"on"})") == "ok");
    });

    test("checker skips the parts check for unchanged rules", [] {
        const std::string stale = R"({"id":"r1","kind":"keep","part":"lamp","value":"off"})";
        const std::string fresh = R"({"id":"r2","kind":"keep","part":"plant-pump","value":"off"})";
        Json stored = automationWith(stale);
        CHECK(problemIn(stale + "," + fresh, &stored) == "ok");
        CHECK(problemIn(R"({"id":"r1","kind":"keep","part":"lamp","value":"on"},)" + fresh, &stored) == "r1");
    });

    test("store keeps automations in order and replaces in place", [] {
        auto folder = freshStoreFolder();
        AutomationStore store(folder.string());
        auto parts = demoRuleParts();
        CHECK(store.put(namedAutomation("a", "First"), parts).outcome == Outcome::Done);
        CHECK(store.put(namedAutomation("b", "Second"), parts).outcome == Outcome::Done);
        CHECK(store.put(namedAutomation("a", "Renamed"), parts).outcome == Outcome::Done);
        CHECK((storedNames(store) == std::vector<std::string>{"Renamed", "Second"}));
        CHECK(*store.document().getNumber("version") == 1);
        std::filesystem::remove_all(folder);
    });

    test("store refuses a taken id when creating", [] {
        AutomationStore store("");
        auto parts = demoRuleParts();
        CHECK(store.create(namedAutomation("a", "First"), parts).outcome == Outcome::Done);
        CHECK(store.create(namedAutomation("a", "Other"), parts).outcome == Outcome::Taken);
        CHECK((storedNames(store) == std::vector<std::string>{"First"}));
    });

    test("store changes nothing on an invalid automation", [] {
        AutomationStore store("");
        auto parts = demoRuleParts();
        store.put(namedAutomation("a", "First"), parts);
        auto before = store.document().dump();
        auto result = store.put(automationWith(R"({"id":"r1","kind":"keep","part":"plant-pump","value":"on"})"), parts);
        CHECK(result.outcome == Outcome::Invalid);
        CHECK(result.problem.ruleId == "r1");
        CHECK(store.document().dump() == before);
    });

    test("store survives a restart", [] {
        auto folder = freshStoreFolder();
        {
            AutomationStore first(folder.string());
            first.put(automationWith(kExampleRules), demoRuleParts());
        }
        AutomationStore second(folder.string());
        CHECK(second.load().empty());
        CHECK(second.document().get("automations")->items().size() == 1);
        CHECK(second.document().get("automations")->items()[0].dump() == automationWith(kExampleRules).dump());
        std::filesystem::remove_all(folder);
    });

    test("store sets an unreadable file aside", [] {
        auto folder = freshStoreFolder();
        std::filesystem::create_directories(folder);
        std::ofstream(folder / "automations.json") << "not json";
        AutomationStore store(folder.string());
        CHECK(!store.load().empty());
        CHECK(store.document().get("automations")->items().empty());
        std::ifstream bad(folder / "automations.json.bad");
        std::string text((std::istreambuf_iterator<char>(bad)), std::istreambuf_iterator<char>());
        CHECK(text == "not json");
        std::filesystem::remove_all(folder);
    });

    test("store sets aside a file it cannot open", [] {
        namespace fs = std::filesystem;
        auto folder = freshStoreFolder();
        fs::create_directories(folder);
        std::ofstream(folder / "automations.json") << "{}";
        fs::permissions(folder / "automations.json", fs::perms::none);
        AutomationStore store(folder.string());
        CHECK(!store.load().empty());
        CHECK(fs::exists(folder / "automations.json.bad"));
        CHECK(store.put(namedAutomation("a", "First"), demoRuleParts()).outcome == Outcome::Done);
        CHECK(fs::exists(folder / "automations.json.bad"));
        std::error_code ignored;
        fs::permissions(folder / "automations.json.bad", fs::perms::owner_all, ignored);
        fs::permissions(folder / "automations.json", fs::perms::owner_all, ignored);
        fs::remove_all(folder);
    });

    test("store says so when it cannot set a file aside", [] {
        namespace fs = std::filesystem;
        auto folder = freshStoreFolder();
        fs::create_directories(folder);
        std::ofstream(folder / "automations.json") << "not json";
        fs::permissions(folder, fs::perms::owner_read | fs::perms::owner_exec);
        AutomationStore store(folder.string());
        CHECK(store.load().find("Moved") == std::string::npos);
        CHECK(store.put(namedAutomation("a", "First"), demoRuleParts()).outcome == Outcome::NotSaved);
        fs::permissions(folder, fs::perms::owner_all);
        std::ifstream original(folder / "automations.json");
        std::string text((std::istreambuf_iterator<char>(original)), std::istreambuf_iterator<char>());
        CHECK(text == "not json");
        fs::remove_all(folder);
    });

    test("store reports a write that fails when the file is flushed", [] {
        auto folder = freshStoreFolder();
        AutomationStore store(folder.string());
        CHECK(store.put(namedAutomation("a", "First"), demoRuleParts()).outcome == Outcome::Done);
        // Files may grow to 16 bytes, so the write fails only when the stream's buffer is flushed.
        rlimit saved{};
        getrlimit(RLIMIT_FSIZE, &saved);
        rlimit small = saved;
        small.rlim_cur = 16;
        auto previous = std::signal(SIGXFSZ, SIG_IGN);
        setrlimit(RLIMIT_FSIZE, &small);
        auto outcome = store.put(namedAutomation("b", "Second"), demoRuleParts()).outcome;
        setrlimit(RLIMIT_FSIZE, &saved);
        std::signal(SIGXFSZ, previous);
        CHECK(outcome == Outcome::NotSaved);
        CHECK((storedNames(store) == std::vector<std::string>{"First"}));
        CHECK(!std::filesystem::exists(folder / "automations.json.tmp"));
        AutomationStore reloaded(folder.string());
        CHECK(reloaded.load().empty());
        CHECK((storedNames(reloaded) == std::vector<std::string>{"First"}));
        std::filesystem::remove_all(folder);
    });

    test("store without a folder keeps automations in memory", [] {
        AutomationStore store("");
        CHECK(!store.load().empty());
        CHECK(store.put(namedAutomation("a", "First"), demoRuleParts()).outcome == Outcome::Done);
        CHECK((storedNames(store) == std::vector<std::string>{"First"}));
    });

    test("store removes", [] {
        auto folder = freshStoreFolder();
        AutomationStore store(folder.string());
        store.put(namedAutomation("a", "First"), demoRuleParts());
        CHECK(store.remove("a").outcome == Outcome::Done);
        CHECK(storedNames(store).empty());
        CHECK(store.remove("a").outcome == Outcome::Missing);
        AutomationStore reloaded(folder.string());
        reloaded.load();
        CHECK(storedNames(reloaded).empty());
        std::filesystem::remove_all(folder);
    });

    test("API stores, lists and deletes automations", [] {
        Rig r;
        AutomationStore store("");
        Api api(r.hub, "secret-token-1234", nullptr, &store);
        const std::string example = automationWith(kExampleRules).dump();
        auto put = api.handle(authed("PUT", "/api/v1/automations/water-fern", example));
        CHECK(put.status == 200);
        CHECK(Json::parse(put.body)->dump() == example);
        auto list = Json::parse(api.handle(authedGet("/api/v1/automations")).body);
        CHECK(list && list->get("automations")->items().size() == 1);
        CHECK(api.handle(authed("DELETE", "/api/v1/automations/water-fern")).status == 204);
        CHECK(api.handle(authed("DELETE", "/api/v1/automations/water-fern")).status == 404);
    });

    test("API rejects automations with the failing rule", [] {
        Rig r;
        AutomationStore store("");
        Api api(r.hub, "secret-token-1234", nullptr, &store);
        auto bad = automationWith(R"({"id":"r1","kind":"keep","part":"plant-pump","value":"off"},)"
                                  R"({"id":"r2","kind":"keep","part":"plant-pump","value":"on"})");
        auto res = api.handle(authed("PUT", "/api/v1/automations/water-fern", bad.dump()));
        CHECK(res.status == 422);
        auto body = Json::parse(res.body);
        CHECK(body && body->getString("ruleId") == "r2" && body->getString("code") == "invalid_automation");
        CHECK(body && !body->getString("message")->empty());
        auto list = Json::parse(api.handle(authedGet("/api/v1/automations")).body);
        CHECK(list->get("automations")->items().empty());
    });

    test("API checks the automation id and body", [] {
        Rig r;
        AutomationStore store("");
        Api api(r.hub, "secret-token-1234", nullptr, &store);
        auto other = api.handle(authed("PUT", "/api/v1/automations/other", automationWith("").dump()));
        CHECK(other.status == 422);
        CHECK(Json::parse(other.body)->get("ruleId")->isNull());
        CHECK(api.handle(authed("PUT", "/api/v1/automations/water-fern", "[]")).status == 400);
        CHECK(api.handle(authed("PUT", "/api/v1/automations/water-fern", "{")).status == 400);
        auto noType = authed("PUT", "/api/v1/automations/water-fern", automationWith("").dump());
        noType.headers.erase("content-type");
        CHECK(api.handle(noType).status == 415);
        CHECK(api.handle(authed("POST", "/api/v1/automations/water-fern", "{}")).status == 405);
        CHECK(api.handle(authed("POST", "/api/v1/automations", "{}")).status == 405);
        auto anonymous = authedGet("/api/v1/automations");
        anonymous.headers.erase("authorization");
        CHECK(api.handle(anonymous).status == 401);
    });

    test("API creates only when asked", [] {
        Rig r;
        AutomationStore store("");
        Api api(r.hub, "secret-token-1234", nullptr, &store);
        const std::string body = automationWith("").dump();
        const std::map<std::string, std::string> createOnly = {{"if-none-match", "*"}};
        CHECK(api.handle(authed("PUT", "/api/v1/automations/water-fern", body, createOnly)).status == 200);
        auto taken = api.handle(authed("PUT", "/api/v1/automations/water-fern", body, createOnly));
        CHECK(taken.status == 412);
        CHECK(Json::parse(taken.body)->getString("code") == "automation_exists");
        CHECK(api.handle(authed("PUT", "/api/v1/automations/water-fern", body)).status == 200);
    });

    test("API without a store has no automations endpoints", [] {
        Rig r;
        Api api(r.hub, "secret-token-1234");
        CHECK(api.handle(authedGet("/api/v1/automations")).status == 404);
    });

    test("API checks automations against the hub's parts", [] {
        Rig r;
        AutomationStore store("");
        Api api(r.hub, "secret-token-1234", nullptr, &store);
        CHECK(api.handle(authed("PUT", "/api/v1/automations/water-fern", automationWith(kExampleRules).dump())).status == 200);
        auto lamp = automationWith(R"({"id":"r1","kind":"keep","part":"lamp","value":"off"})");
        auto res = api.handle(authed("PUT", "/api/v1/automations/water-fern", lamp.dump()));
        CHECK(res.status == 422);
        CHECK(Json::parse(res.body)->getString("message") == std::string("No part \"lamp\"."));
        auto pump = automationWith(whenRule(R"({"every":"30m"})", pumpCommand("on", R"(,"for":"1m")")));
        res = api.handle(authed("PUT", "/api/v1/automations/water-fern", pump.dump()));
        CHECK(Json::parse(res.body)->getString("message") == std::string("Plant pump can only be on for up to 30 seconds."));
    });

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
