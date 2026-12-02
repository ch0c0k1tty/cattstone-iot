#include "api.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace mitty {

namespace {

HttpResponse jsonResponse(int status, const Json& body) {
    HttpResponse r;
    r.status = status;
    r.body = body.dump();
    return r;
}

HttpResponse errorResponse(int status, const std::string& code, const std::string& message) {
    Json j = Json::object();
    j.set("code", code).set("message", message);
    return jsonResponse(status, j);
}

std::vector<std::string> splitPath(const std::string& path) {
    std::vector<std::string> parts;
    std::stringstream ss(path);
    std::string item;
    while (std::getline(ss, item, '/')) if (!item.empty()) parts.push_back(item);
    return parts;
}

const Bud* findBud(const Snapshot& s, const std::string& id) {
    for (const auto& b : s.buds) if (b.id == id) return &b;
    return nullptr;
}

Json readingJson(const Part& p, const Reading& r) {
    Json j = Json::object();
    j.set("property", p.property);
    j.set("value", r.known ? Json(r.value) : Json(nullptr));
    j.set("unit", p.unit);
    j.set("quality", r.known ? "known" : "unknown");
    j.set("ageMs", r.ageMs >= 0 ? Json(r.ageMs) : Json(nullptr));
    j.set("reason", r.known ? Json(nullptr) : Json(r.reason));
    return j;
}

Json budJson(const Bud& b) {
    Json j = Json::object();
    j.set("id", b.id).set("name", b.name).set("online", b.online);
    j.set("lastSeenAt", b.lastSeenMs ? Json(formatIso(b.lastSeenMs)) : Json(nullptr));
    j.set("batteryPercent", nullptr).set("firmwareVersion", nullptr);
    Json ids = Json::array();
    for (const auto& id : b.partIds) ids.push(id);
    j.set("partIds", ids);
    return j;
}

Json partJson(const Part& p, const Snapshot& s) {
    const Bud* bud = findBud(s, p.budId);
    Json j = Json::object();
    j.set("id", p.id).set("name", p.name);
    j.set("kind", p.kind == PartKind::Sensor ? "sensor" : "actor");
    j.set("partTypeId", p.partTypeId).set("hardwareUnit", nullptr).set("budId", p.budId);
    j.set("online", bud ? bud->online : false);
    Json builds = Json::array();
    builds.push(s.watering.buildId);
    j.set("buildIds", builds);
    Json readings = Json::array();
    if (p.kind == PartKind::Sensor) {
        readings.push(readingJson(p, readingOf(p, bud, s.nowMs)));
        j.set("actorState", nullptr);
    } else {
        Json st = Json::object();
        st.set("desired", p.desired);
        st.set("reported", p.reported ? Json(*p.reported) : Json(nullptr));
        st.set("pending", p.pending).set("safeState", p.safeState).set("maxRunSeconds", p.maxRunSeconds);
        j.set("actorState", st);
    }
    j.set("readings", readings);
    j.set("properties", Json::object());
    j.set("lastActivatedAt", p.lastOnAtMs ? Json(formatIso(p.lastOnAtMs)) : Json(nullptr));
    return j;
}

Json commandJson(const Command& c) {
    Json j = Json::object();
    j.set("id", c.id).set("partId", c.partId).set("requestedState", c.requestedState);
    j.set("status", c.status).set("reason", c.reason.empty() ? Json(nullptr) : Json(c.reason));
    j.set("createdAt", formatIso(c.createdMs)).set("updatedAt", formatIso(c.updatedMs));
    return j;
}

Json faultJson(const Fault& f) {
    Json j = Json::object();
    j.set("id", f.id).set("since", formatIso(f.sinceMs)).set("severity", f.severity).set("message", f.message);
    j.set("partId", f.partId.empty() ? Json(nullptr) : Json(f.partId)).set("buildId", nullptr);
    return j;
}

Json systemJson(const Snapshot& s) {
    Json j = Json::object();
    j.set("hubId", s.info.hubId).set("name", s.info.name).set("apiVersion", s.info.apiVersion);
    j.set("softwareVersion", s.info.softwareVersion).set("clockTrusted", s.clockTrusted).set("onBattery", nullptr);
    return j;
}

Json buildJson(const Snapshot& s) {
    Json j = Json::object();
    j.set("id", s.watering.buildId).set("name", "Fern").set("active", true).set("blueprintId", nullptr);
    Json ids = Json::array();
    for (const auto& p : s.parts) ids.push(p.id);
    j.set("partIds", ids).set("subbuildIds", Json::array());
    Json actions = Json::array();
    actions.push(s.watering.actionId);
    j.set("actionIds", actions).set("hideSubbuildActions", false);
    return j;
}

bool constantTimeEquals(const std::string& a, const std::string& b) {
    unsigned char diff = static_cast<unsigned char>(a.size() != b.size());
    size_t n = std::max(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        unsigned char ca = i < a.size() ? static_cast<unsigned char>(a[i]) : 0;
        unsigned char cb = i < b.size() ? static_cast<unsigned char>(b[i]) : 0;
        diff |= static_cast<unsigned char>(ca ^ cb);
    }
    return diff == 0;
}

// Parses ?from=&to=&limit= for the history endpoints. Returns an error message, or "" when fine.
std::string parseHistoryQuery(const std::map<std::string, std::string>& q, int64_t nowMs,
                              int64_t& from, int64_t& to, size_t& limit) {
    from = nowMs - 24LL * 60 * 60 * 1000;
    to = nowMs;
    limit = 500;
    auto f = q.find("from");
    if (f != q.end()) { auto v = parseIso(f->second); if (!v) return "\"from\" must be a UTC date-time like 2026-11-28T18:00:00Z."; from = *v; }
    auto t = q.find("to");
    if (t != q.end()) { auto v = parseIso(t->second); if (!v) return "\"to\" must be a UTC date-time like 2026-11-28T18:00:00Z."; to = *v; }
    auto l = q.find("limit");
    if (l != q.end()) {
        char* end = nullptr;
        long v = std::strtol(l->second.c_str(), &end, 10);
        if (end == l->second.c_str() || *end != '\0' || v < 1 || v > 2000) return "\"limit\" must be between 1 and 2000.";
        limit = static_cast<size_t>(v);
    }
    if (from > to) return "\"from\" must not be after \"to\".";
    return "";
}

// The parts as the rule checker sees them.
std::vector<RulePart> rulePartsOf(const Snapshot& s) {
    std::vector<RulePart> parts;
    for (const auto& p : s.parts) {
        RulePart part;
        part.id = p.id;
        part.name = p.name;
        part.sensor = p.kind == PartKind::Sensor;
        part.unit = p.unit;
        part.safeState = p.safeState;
        part.maxRunSeconds = p.maxRunSeconds;
        parts.push_back(part);
    }
    return parts;
}

HttpResponse invalidAutomation(const Problem& problem) {
    Json j = Json::object();
    j.set("code", "invalid_automation").set("message", problem.message);
    j.set("ruleId", problem.ruleId.empty() ? Json() : Json(problem.ruleId));
    return jsonResponse(422, j);
}

// The HTTP answer for every automation store result.
HttpResponse responseFor(const StoreResult& result, HttpResponse ok) {
    switch (result.outcome) {
        case Outcome::Done: return ok;
        case Outcome::Invalid: return invalidAutomation(result.problem);
        case Outcome::Taken: return errorResponse(412, "automation_exists", "An automation with this id already exists.");
        case Outcome::Missing: return errorResponse(404, "not_found", "That automation does not exist.");
        case Outcome::NotSaved: return errorResponse(500, "not_saved", result.problem.message);
    }
    return errorResponse(500, "not_saved", "The automation was not saved.");
}

}  // namespace

Api::Api(Hub& hub, std::string bearerToken, DevControls* dev, AutomationStore* automations)
    : hub_(hub), token_(std::move(bearerToken)), dev_(dev), automations_(automations) {}

bool Api::authorized(const HttpRequest& request) const {
    std::string h = request.header("authorization");
    const std::string prefix = "Bearer ";
    if (h.compare(0, prefix.size(), prefix) != 0) return false;
    return constantTimeEquals(h.substr(prefix.size()), token_);
}

HttpResponse Api::handle(const HttpRequest& request) {
    if (request.path == "/health") {
        if (request.method != "GET" && request.method != "HEAD") return errorResponse(405, "method_not_allowed", "Use GET.");
        Json j = Json::object();
        j.set("status", "ok");
        return jsonResponse(200, j);
    }
    if (!authorized(request)) {
        HttpResponse r = errorResponse(401, "unauthorized", "Sign in to use this API.");
        r.headers["WWW-Authenticate"] = "Bearer";
        return r;
    }
    return route(request);
}

HttpResponse Api::route(const HttpRequest& req) {
    const std::vector<std::string> seg = splitPath(req.path);
    const bool get = req.method == "GET" || req.method == "HEAD";
    const bool post = req.method == "POST";

    if (seg.size() >= 2 && seg[0] == "api" && seg[1] == "v1") {
        const size_t n = seg.size();

        if (n == 3 && seg[2] == "system") {
            if (!get) return errorResponse(405, "method_not_allowed", "Use GET.");
            return jsonResponse(200, systemJson(hub_.snapshot()));
        }

        if (n == 3 && seg[2] == "space") {
            if (!get) return errorResponse(405, "method_not_allowed", "Use GET.");
            Snapshot s = hub_.snapshot();
            Json j = Json::object();
            j.set("generatedAt", formatIso(s.nowMs)).set("hub", systemJson(s));
            Json buds = Json::array(), parts = Json::array(), builds = Json::array(), faults = Json::array();
            for (const auto& b : s.buds) buds.push(budJson(b));
            for (const auto& p : s.parts) parts.push(partJson(p, s));
            builds.push(buildJson(s));
            for (const auto& f : s.faults) faults.push(faultJson(f));
            j.set("buds", buds).set("parts", parts).set("builds", builds).set("faults", faults);
            return jsonResponse(200, j);
        }

        if (n == 3 && seg[2] == "buds") {
            if (!get) return errorResponse(405, "method_not_allowed", "Use GET.");
            Snapshot s = hub_.snapshot();
            Json items = Json::array();
            for (const auto& b : s.buds) items.push(budJson(b));
            Json j = Json::object();
            j.set("items", items);
            return jsonResponse(200, j);
        }

        if (n == 3 && seg[2] == "faults") {
            if (!get) return errorResponse(405, "method_not_allowed", "Use GET.");
            Snapshot s = hub_.snapshot();
            Json items = Json::array();
            for (const auto& f : s.faults) items.push(faultJson(f));
            Json j = Json::object();
            j.set("items", items);
            return jsonResponse(200, j);
        }

        if (n == 3 && seg[2] == "parts") {
            if (!get) return errorResponse(405, "method_not_allowed", "Use GET.");
            auto q = parseQuery(req.query);
            std::string kind = q.count("kind") ? q["kind"] : "";
            if (!kind.empty() && kind != "sensor" && kind != "actor")
                return errorResponse(400, "bad_request", "kind must be sensor or actor.");
            Snapshot s = hub_.snapshot();
            Json items = Json::array();
            for (const auto& p : s.parts) {
                const char* k = p.kind == PartKind::Sensor ? "sensor" : "actor";
                if (!kind.empty() && kind != k) continue;
                items.push(partJson(p, s));
            }
            Json j = Json::object();
            j.set("items", items);
            return jsonResponse(200, j);
        }

        if (n == 4 && seg[2] == "parts") {
            if (!get) return errorResponse(405, "method_not_allowed", "Use GET.");
            Snapshot s = hub_.snapshot();
            for (const auto& p : s.parts) if (p.id == seg[3]) return jsonResponse(200, partJson(p, s));
            return errorResponse(404, "not_found", "That part does not exist.");
        }

        // GET /parts/{id}/readings: sensor history (raw points only for now)
        // GET /parts/{id}/state-history: actor on/off history
        if (n == 5 && seg[2] == "parts" && (seg[4] == "readings" || seg[4] == "state-history")) {
            if (!get) return errorResponse(405, "method_not_allowed", "Use GET.");
            const bool wantSensor = seg[4] == "readings";
            Snapshot s = hub_.snapshot();
            const Part* part = nullptr;
            for (const auto& p : s.parts) if (p.id == seg[3]) part = &p;
            if (!part) return errorResponse(404, "not_found", "That part does not exist.");
            if ((part->kind == PartKind::Sensor) != wantSensor)
                return errorResponse(400, "bad_request", wantSensor ? "Use /state-history for actors." : "Use /readings for sensors.");

            auto q = parseQuery(req.query);
            if (q.count("resolution") && q["resolution"] != "raw")
                return errorResponse(400, "bad_request", "Only resolution=raw is supported so far.");
            if (q.count("property") && q["property"] != part->property && wantSensor)
                return errorResponse(400, "bad_request", "That part has no reading named \"" + q["property"] + "\".");
            int64_t from, to; size_t limit;
            std::string err = parseHistoryQuery(q, s.nowMs, from, to, limit);
            if (!err.empty()) return errorResponse(400, "bad_request", err);

            Json points = Json::array();
            for (const auto& pt : hub_.history(part->id, from, to, limit)) {
                Json o = Json::object();
                o.set("at", formatIso(pt.atMs));
                if (wantSensor) {
                    o.set("value", pt.known ? Json(pt.value) : Json(nullptr)).set("min", nullptr).set("max", nullptr);
                } else {
                    o.set("value", pt.state.empty() ? Json(nullptr) : Json(pt.state));
                    o.set("source", pt.source.empty() ? Json("system") : Json(pt.source));
                }
                points.push(o);
            }
            Json j = Json::object();
            j.set("partId", part->id);
            if (wantSensor) j.set("property", part->property).set("unit", part->unit);
            j.set("points", points).set("nextCursor", nullptr);
            return jsonResponse(200, j);
        }

        if (n == 5 && seg[2] == "parts" && seg[4] == "commands") {
            if (!post) return errorResponse(405, "method_not_allowed", "Use POST.");
            if (req.header("content-type").find("application/json") == std::string::npos)
                return errorResponse(415, "unsupported_media_type", "Send Content-Type: application/json.");
            auto body = Json::parse(req.body);
            if (!body || !body->isObject()) return errorResponse(400, "bad_request", "Body must be a JSON object.");

            CommandInput in;
            auto state = body->getString("state");
            auto expires = body->getString("expiresAt");
            if (!state) return errorResponse(400, "bad_request", "\"state\" is required.");
            if (!expires) return errorResponse(400, "bad_request", "\"expiresAt\" is required.");
            auto expiresMs = parseIso(*expires);
            if (!expiresMs) return errorResponse(400, "bad_request", "\"expiresAt\" must be a UTC date-time like 2026-11-28T18:00:00Z.");
            in.state = *state;
            in.expiresAtMs = *expiresMs;
            if (const Json* d = body->get("durationSeconds")) {
                if (!d->isNumber() || d->asNumber() != std::floor(d->asNumber()) || d->asNumber() < 0 || d->asNumber() > 86400)
                    return errorResponse(400, "bad_request", "\"durationSeconds\" must be a whole number of seconds.");
                in.durationSeconds = static_cast<int>(d->asNumber());
            }
            std::string key = req.header("idempotency-key");
            if (key.size() > 100) return errorResponse(400, "bad_request", "Idempotency-Key is too long.");
            in.idempotencyKey = key;

            CommandResult r = hub_.submitCommand(seg[3], in, "user");
            if (!r.ok) return errorResponse(r.httpStatus, r.code, r.message);
            return jsonResponse(202, commandJson(r.command));
        }

        if (n == 4 && seg[2] == "commands") {
            if (!get) return errorResponse(405, "method_not_allowed", "Use GET.");
            auto c = hub_.getCommand(seg[3]);
            if (!c) return errorResponse(404, "not_found", "That command does not exist or is no longer kept.");
            return jsonResponse(200, commandJson(*c));
        }

        if (automations_ && n == 3 && seg[2] == "automations") {
            if (!get) return errorResponse(405, "method_not_allowed", "Use GET.");
            return listAutomations();
        }

        if (automations_ && n == 4 && seg[2] == "automations") {
            if (req.method == "PUT") return putAutomation(req, seg[3]);
            if (req.method == "DELETE") return deleteAutomation(seg[3]);
            return errorResponse(405, "method_not_allowed", "Use PUT or DELETE.");
        }

        if (n == 3 && seg[2] == "activity") {
            if (!get) return errorResponse(405, "method_not_allowed", "Use GET.");
            auto q = parseQuery(req.query);
            size_t limit = 100;
            if (q.count("limit")) {
                char* end = nullptr;
                long v = std::strtol(q["limit"].c_str(), &end, 10);
                if (end == q["limit"].c_str() || *end != '\0' || v < 1 || v > 500)
                    return errorResponse(400, "bad_request", "limit must be between 1 and 500.");
                limit = static_cast<size_t>(v);
            }
            Json items = Json::array();
            for (const auto& e : hub_.activity(limit)) {
                Json j = Json::object();
                j.set("id", e.id).set("at", formatIso(e.atMs)).set("type", e.type);
                j.set("buildId", nullptr).set("actionId", nullptr);
                j.set("partId", e.partId.empty() ? Json(nullptr) : Json(e.partId));
                j.set("message", e.message).set("detail", nullptr);
                items.push(j);
            }
            Json j = Json::object();
            j.set("items", items).set("nextCursor", nullptr);
            return jsonResponse(200, j);
        }
    }

    if (dev_ && seg.size() == 2 && seg[0] == "dev" && seg[1] == "sim") {
        if (!post) return errorResponse(405, "method_not_allowed", "Use POST.");
        auto body = Json::parse(req.body);
        if (!body || !body->isObject()) return errorResponse(400, "bad_request", "Body must be a JSON object.");
        std::string err = dev_->apply(*body);
        if (!err.empty()) return errorResponse(400, "bad_request", err);
        Json j = Json::object();
        j.set("status", "ok");
        return jsonResponse(200, j);
    }

    return errorResponse(404, "not_found", "No such endpoint.");
}

HttpResponse Api::listAutomations() const {
    return jsonResponse(200, automations_->document());
}

HttpResponse Api::putAutomation(const HttpRequest& req, const std::string& id) {
    if (req.header("content-type").find("application/json") == std::string::npos)
        return errorResponse(415, "unsupported_media_type", "Send Content-Type: application/json.");
    auto body = Json::parse(req.body);
    if (!body || !body->isObject()) return errorResponse(400, "bad_request", "Body must be a JSON object.");
    if (body->getString("id") != id)
        return invalidAutomation({"", "The automation's id must match the one in the address."});
    const auto parts = rulePartsOf(hub_.snapshot());
    const bool createOnly = req.header("if-none-match") == "*";
    StoreResult result = createOnly ? automations_->create(*body, parts) : automations_->put(*body, parts);
    return responseFor(result, jsonResponse(200, *body));
}

HttpResponse Api::deleteAutomation(const std::string& id) {
    HttpResponse removed;
    removed.status = 204;
    return responseFor(automations_->remove(id), removed);
}

}  // namespace mitty
