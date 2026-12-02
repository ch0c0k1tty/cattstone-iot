#pragma once
// The household's automations, checked by rule_check and kept in one JSON file.
#include <mutex>
#include <string>
#include <vector>

#include "json.hpp"
#include "rule_check.hpp"

namespace mitty {

// Every store write answers with one of these, so put, create and remove read
// the same way.
enum class Outcome { Done, Invalid, Taken, Missing, NotSaved };

struct StoreResult {
  Outcome outcome;
  Problem problem;  // Invalid: the checker's problem. NotSaved: the message
                    // says why.
};

// Thread-safe: the HTTP server calls it from several threads.
class AutomationStore {
 public:
  // Keeps automations in `<dataDir>/automations.json`. An empty dataDir keeps
  // them in memory.
  explicit AutomationStore(std::string dataDir);

  // Reads the file. Returns a line for the hub to print, or "" when there is
  // nothing to say.
  std::string load();

  // {"version": 1, "automations": [...]}, in the order they were first stored.
  Json document() const;

  // Creates the automation, or replaces the one with its id in place.
  StoreResult put(const Json& automation, const std::vector<RulePart>& parts);
  // Creates the automation. Taken when its id is already stored.
  StoreResult create(const Json& automation,
                     const std::vector<RulePart>& parts);
  // Missing when there is no automation with this id.
  StoreResult remove(const std::string& id);

 private:
  StoreResult store(const Json& automation, const std::vector<RulePart>& parts,
                    bool replaceAllowed);
  StoreResult commit(std::vector<Json> next);

  std::string dataDir_;
  mutable std::mutex mutex_;
  std::vector<Json> automations_;
};

}  // namespace mitty
