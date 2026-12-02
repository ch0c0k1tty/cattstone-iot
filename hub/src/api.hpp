#pragma once
// HTTP routing for the hub API (see docs/openapi.yaml). Requests are authenticated with a bearer token.
#include <string>

#include "automations.hpp"
#include "http.hpp"
#include "hub.hpp"
#include "json.hpp"

namespace mitty {

// Optional development hooks for the simulated bud. Never enabled on a real deployment.
class DevControls {
public:
    virtual ~DevControls() = default;
    // Returns an empty string on success, or an error message.
    virtual std::string apply(const Json& body) = 0;
};

class Api {
public:
    // Without an automation store, the /api/v1/automations paths answer 404 like any unknown path.
    Api(Hub& hub, std::string bearerToken, DevControls* dev = nullptr, AutomationStore* automations = nullptr);
    HttpResponse handle(const HttpRequest& request);

private:
    HttpResponse route(const HttpRequest& request);
    bool authorized(const HttpRequest& request) const;
    HttpResponse listAutomations() const;
    HttpResponse putAutomation(const HttpRequest& request, const std::string& id);
    HttpResponse deleteAutomation(const std::string& id);

    Hub& hub_;
    std::string token_;
    DevControls* dev_;
    AutomationStore* automations_;
};

}  // namespace mitty
