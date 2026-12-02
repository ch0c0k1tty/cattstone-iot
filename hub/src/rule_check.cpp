#include "rule_check.hpp"

#include <algorithm>
#include <map>
#include <regex>
#include <set>

namespace mitty {
namespace {

const std::regex kIdPattern("^[a-z0-9]+(-[a-z0-9]+)*$");
const std::regex kDurationPattern("^[1-9][0-9]*[smh]$");
const std::regex kTimePattern("^([01][0-9]|2[0-3]):[0-5][0-9]$");
constexpr double kPercentMax = 100;
const std::vector<std::string> kActorValues = {"on", "off"};

struct Fields {
  std::vector<std::string> required;
  std::vector<std::string> optional;
};

// The fields each object in the format may have. The unknown-field and
// missing-field checks read only these tables.
const Fields kAutomationFields{{"id", "name", "rules"}, {}};
const std::map<std::string, Fields> kRuleFields = {
    {"keep", {{"id", "kind", "part", "value"}, {"while"}}},
    {"never", {{"id", "kind", "part", "value"}, {"while"}}},
    {"when", {{"id", "kind", "trigger", "do"}, {"onlyIf"}}},
    {"alert", {{"id", "kind", "message", "while"}, {}}},
};
const Fields kTriggerFields{{}, {"every", "at"}};
const Fields kConditionFields{{"reading"}, {"below", "above"}};
const Fields kCommandFields{{"part", "value"}, {"for"}};

using Result = std::optional<Problem>;

Result fail(const std::string& ruleId, std::string message) {
  return Problem{ruleId, std::move(message)};
}

bool contains(const std::vector<std::string>& list, const std::string& value) {
  return std::find(list.begin(), list.end(), value) != list.end();
}

std::string quoted(const std::string& s) { return "\"" + s + "\""; }

// What is wrong with an object's fields, as a sentence, or "" when nothing is.
std::string fieldProblem(const Json& object, const Fields& fields,
                         const std::string& what) {
  if (!object.isObject()) return what + " must be an object.";
  for (const auto& key : fields.required)
    if (!object.get(key)) return what + " is missing " + quoted(key) + ".";
  for (const auto& [key, value] : object.members())
    if (!contains(fields.required, key) && !contains(fields.optional, key))
      return what + " has no field " + quoted(key) + ".";
  return "";
}

bool matches(const Json* value, const std::regex& pattern) {
  return value && value->isString() &&
         std::regex_match(value->asString(), pattern);
}

bool isText(const Json* value) {
  return value && value->isString() && !value->asString().empty();
}

// Whether a duration already matched against kDurationPattern lasts at most
// `limit` seconds. It stops reading digits once the duration is too long, so no
// length overflows.
bool lastsAtMost(const std::string& duration, long limit) {
  const long unit = duration.back() == 'h'   ? 3600
                    : duration.back() == 'm' ? 60
                                             : 1;
  long amount = 0;
  for (char digit : duration.substr(0, duration.size() - 1)) {
    amount = amount * 10 + (digit - '0');
    if (amount * unit > limit) return false;
  }
  return true;
}

const RulePart* partById(const std::vector<RulePart>& parts,
                         const std::string& id) {
  for (const auto& part : parts)
    if (part.id == id) return &part;
  return nullptr;
}

std::string label(const RulePart& part) {
  return part.name.empty() ? part.id : part.name;
}

// --- Shape: the format alone, without the hub's parts
// ---------------------------------

Result checkConditionShape(const Json& condition, const std::string& ruleId) {
  auto problem = fieldProblem(condition, kConditionFields, "A condition");
  if (!problem.empty()) return fail(ruleId, problem);
  if (!isText(condition.get("reading")))
    return fail(ruleId, "A condition's reading must be a part id.");
  const Json* below = condition.get("below");
  const Json* above = condition.get("above");
  if (!below == !above)
    return fail(ruleId,
                "A condition needs exactly one of \"below\" and \"above\".");
  if (!(below ? below : above)->isNumber())
    return fail(ruleId, "A condition compares with a number.");
  return std::nullopt;
}

Result checkTriggerShape(const Json& trigger, const std::string& ruleId) {
  auto problem = fieldProblem(trigger, kTriggerFields, "A trigger");
  if (!problem.empty()) return fail(ruleId, problem);
  const Json* every = trigger.get("every");
  const Json* at = trigger.get("at");
  if (!every == !at)
    return fail(ruleId, "A trigger needs exactly one of \"every\" and \"at\".");
  if (every && !matches(every, kDurationPattern))
    return fail(ruleId, "\"every\" must be a duration such as \"30m\".");
  if (at && !matches(at, kTimePattern))
    return fail(ruleId, "\"at\" must be a time such as \"07:00\".");
  return std::nullopt;
}

Result checkCommandShape(const Json& command, const std::string& ruleId) {
  auto problem = fieldProblem(command, kCommandFields, "A command");
  if (!problem.empty()) return fail(ruleId, problem);
  if (!isText(command.get("part")) || !isText(command.get("value")))
    return fail(ruleId, "A command needs a part and a value.");
  const Json* length = command.get("for");
  if (length && !matches(length, kDurationPattern))
    return fail(ruleId, "\"for\" must be a duration such as \"10s\".");
  return std::nullopt;
}

Result checkRuleShape(const Json& rule) {
  if (!rule.isObject()) return fail("", "Each rule must be an object.");
  const Json* id = rule.get("id");
  const std::string ruleId = id && id->isString() ? id->asString() : "";
  if (!matches(id, kIdPattern))
    return fail(ruleId,
                "A rule id uses lowercase letters, digits and hyphens.");
  auto kind = rule.getString("kind");
  auto fields = kind ? kRuleFields.find(*kind) : kRuleFields.end();
  if (fields == kRuleFields.end())
    return fail(ruleId, "A rule's kind must be keep, never, when or alert.");
  auto problem = fieldProblem(rule, fields->second, "A " + *kind + " rule");
  if (!problem.empty()) return fail(ruleId, problem);

  if (*kind == "keep" || *kind == "never") {
    if (!isText(rule.get("part")) || !isText(rule.get("value")))
      return fail(ruleId, "A " + *kind + " rule needs a part and a value.");
  }
  if (*kind == "alert" && !isText(rule.get("message")))
    return fail(ruleId, "An alert needs a message.");
  if (const Json* condition = rule.get("while"))
    if (auto p = checkConditionShape(*condition, ruleId)) return p;
  if (*kind != "when") return std::nullopt;

  if (auto p = checkTriggerShape(*rule.get("trigger"), ruleId)) return p;
  if (const Json* onlyIf = rule.get("onlyIf"))
    if (auto p = checkConditionShape(*onlyIf, ruleId)) return p;
  const Json& commands = *rule.get("do");
  if (commands.type() != Json::Type::Array || commands.items().empty())
    return fail(ruleId, "A when rule needs at least one command.");
  for (const auto& command : commands.items())
    if (auto p = checkCommandShape(command, ruleId)) return p;
  return std::nullopt;
}

// --- Parts: what the hub's parts allow
// ------------------------------------------------

Result checkCondition(const Json& condition, const std::string& ruleId,
                      const std::vector<RulePart>& parts) {
  const std::string id = *condition.getString("reading");
  const RulePart* part = partById(parts, id);
  if (!part) return fail(ruleId, "No part " + quoted(id) + ".");
  if (!part->sensor) return fail(ruleId, label(*part) + " has no reading.");
  double limit = condition.get("below") ? *condition.getNumber("below")
                                        : *condition.getNumber("above");
  if (part->unit == "%" && (limit < 0 || limit > kPercentMax))
    return fail(ruleId, label(*part) + " reads from 0 to 100%.");
  return std::nullopt;
}

// The actor named by `id` when it accepts `value`, or the problem.
Result checkActorValue(const std::string& id, const std::string& value,
                       const std::string& ruleId,
                       const std::vector<RulePart>& parts,
                       const RulePart*& actor) {
  actor = partById(parts, id);
  if (!actor) return fail(ruleId, "No part " + quoted(id) + ".");
  if (actor->sensor)
    return fail(ruleId, label(*actor) + " cannot be controlled.");
  if (!contains(kActorValues, value))
    return fail(ruleId, label(*actor) + " has no value " + quoted(value) + ".");
  return std::nullopt;
}

Result checkCommand(const Json& command, const std::string& ruleId,
                    const std::vector<RulePart>& parts) {
  const std::string value = *command.getString("value");
  const RulePart* actor = nullptr;
  if (auto p = checkActorValue(*command.getString("part"), value, ruleId, parts,
                               actor))
    return p;
  if (value == actor->safeState) return std::nullopt;
  auto length = command.getString("for");
  const std::string limit = std::to_string(actor->maxRunSeconds) + " seconds";
  if (!length)
    return fail(ruleId, label(*actor) + " can only be " + value +
                            " for up to " + limit + ", so give it a time.");
  if (!lastsAtMost(*length, actor->maxRunSeconds))
    return fail(ruleId, label(*actor) + " can only be " + value +
                            " for up to " + limit + ".");
  return std::nullopt;
}

Result checkKeepOrNever(const Json& rule, const std::vector<RulePart>& parts) {
  const std::string ruleId = *rule.getString("id");
  const std::string value = *rule.getString("value");
  const RulePart* actor = nullptr;
  if (auto p =
          checkActorValue(*rule.getString("part"), value, ruleId, parts, actor))
    return p;
  if (*rule.getString("kind") == "keep" && value != actor->safeState)
    return fail(ruleId,
                label(*actor) + " can only be kept " + actor->safeState + ".");
  return std::nullopt;
}

Result checkRuleParts(const Json& rule, const std::vector<RulePart>& parts) {
  const std::string ruleId = *rule.getString("id");
  const std::string kind = *rule.getString("kind");
  if (kind == "keep" || kind == "never")
    if (auto p = checkKeepOrNever(rule, parts)) return p;
  for (const char* key : {"while", "onlyIf"})
    if (const Json* condition = rule.get(key))
      if (auto p = checkCondition(*condition, ruleId, parts)) return p;
  if (kind == "when")
    for (const auto& command : rule.get("do")->items())
      if (auto p = checkCommand(command, ruleId, parts)) return p;
  return std::nullopt;
}

bool unchangedSinceStored(const Json& rule, const Json* stored) {
  if (!stored || !stored->get("rules")) return false;
  const std::string id = *rule.getString("id");
  for (const auto& old : stored->get("rules")->items())
    if (old.getString("id") == id) return old.dump() == rule.dump();
  return false;
}

}  // namespace

std::optional<Problem> checkAutomation(const Json& automation,
                                       const std::vector<RulePart>& parts,
                                       const Json* stored) {
  auto problem = fieldProblem(automation, kAutomationFields, "An automation");
  if (!problem.empty()) return fail("", problem);
  if (!matches(automation.get("id"), kIdPattern))
    return fail("",
                "An automation id uses lowercase letters, digits and hyphens.");
  if (!isText(automation.get("name")))
    return fail("", "An automation needs a name.");
  const Json& rules = *automation.get("rules");
  if (rules.type() != Json::Type::Array)
    return fail("", "An automation's rules must be a list.");

  std::set<std::string> seen;
  for (const auto& rule : rules.items()) {
    if (auto p = checkRuleShape(rule)) return p;
    const std::string ruleId = *rule.getString("id");
    if (!seen.insert(ruleId).second)
      return fail(ruleId, "Two rules share the id " + quoted(ruleId) + ".");
    if (unchangedSinceStored(rule, stored)) continue;
    if (auto p = checkRuleParts(rule, parts)) return p;
  }
  return std::nullopt;
}

}  // namespace mitty
