#pragma once
// Checks automations against shared/rule_format.md and the hub's parts.
// Knows nothing about files or HTTP, and takes the parts it needs as an argument.
#include <optional>
#include <string>
#include <vector>

#include "json.hpp"

namespace mitty {

// What the checker needs to know about one of the hub's parts.
struct RulePart {
    std::string id;
    bool sensor = false;
    std::string unit;          // sensors
    std::string safeState;     // actors: the resting value
    int maxRunSeconds = 0;     // actors: the longest run away from safeState
    std::string name;          // for messages; the id is used when empty
};

struct Problem {
    std::string ruleId;        // empty when the problem is outside any rule
    std::string message;       // one sentence, shown to the person as is
};

// Checks one automation. `stored` is the automation currently saved under the same id, or
// nullptr. A rule identical to its stored version skips the parts checks, so a rule whose
// part has gone never blocks saving the automation's other rules.
std::optional<Problem> checkAutomation(const Json& automation,
                                       const std::vector<RulePart>& parts,
                                       const Json* stored);

}  // namespace mitty
