#include "automations.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace mitty {
namespace fs = std::filesystem;

namespace {

const char* kFileName = "automations.json";
const char* kTempName = "automations.json.tmp";
const char* kSetAsideName = "automations.json.bad";
constexpr int kFormatVersion = 1;

// The position of the automation with this id, or the list's size if none has
// it.
std::size_t indexOf(const std::vector<Json>& automations,
                    const std::string& id) {
  auto found = std::find_if(
      automations.begin(), automations.end(),
      [&](const Json& automation) { return automation.getString("id") == id; });
  return found - automations.begin();
}

Json documentOf(const std::vector<Json>& automations) {
  Json list = Json::array();
  for (const auto& automation : automations) list.push(automation);
  return Json::object().set("version", kFormatVersion).set("automations", list);
}

// The automations in a file's text, or false when it is not a document this hub
// reads.
bool parseDocument(const std::string& text, std::vector<Json>& automations) {
  auto document = Json::parse(text);
  if (!document || document->getNumber("version") != kFormatVersion)
    return false;
  const Json* list = document->get("automations");
  if (!list || !list->isArray()) return false;
  automations = list->items();
  return true;
}

}  // namespace

AutomationStore::AutomationStore(std::string dataDir)
    : dataDir_(std::move(dataDir)) {}

std::string AutomationStore::load() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (dataDir_.empty())
    return "Automations are kept in memory only. Pass --data-dir to keep them.";
  const fs::path file = fs::path(dataDir_) / kFileName;
  std::error_code error;
  if (!fs::exists(file, error) && !error) return "";
  std::ifstream in(file);
  std::stringstream text;
  if (in) text << in.rdbuf();
  if (in && parseDocument(text.str(), automations_)) return "";

  automations_.clear();
  fs::rename(file, fs::path(dataDir_) / kSetAsideName, error);
  if (error)
    return "Could not read " + file.string() + " or move it aside (" +
           error.message() +
           "). Started with no automations, and saving fails until the file is "
           "fixed.";
  return "Could not read " + file.string() + ". Moved it to " + kSetAsideName +
         " and started with no automations.";
}

Json AutomationStore::document() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return documentOf(automations_);
}

StoreResult AutomationStore::put(const Json& automation,
                                 const std::vector<RulePart>& parts) {
  return store(automation, parts, true);
}

StoreResult AutomationStore::create(const Json& automation,
                                    const std::vector<RulePart>& parts) {
  return store(automation, parts, false);
}

StoreResult AutomationStore::remove(const std::string& id) {
  std::lock_guard<std::mutex> lock(mutex_);
  const std::size_t at = indexOf(automations_, id);
  if (at == automations_.size()) return {Outcome::Missing, {}};
  std::vector<Json> next = automations_;
  next.erase(next.begin() + at);
  return commit(std::move(next));
}

StoreResult AutomationStore::store(const Json& automation,
                                   const std::vector<RulePart>& parts,
                                   bool replaceAllowed) {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto id = automation.getString("id");
  const std::size_t at = id ? indexOf(automations_, *id) : automations_.size();
  const Json* stored = at < automations_.size() ? &automations_[at] : nullptr;
  if (stored && !replaceAllowed) return {Outcome::Taken, {}};
  if (auto problem = checkAutomation(automation, parts, stored))
    return {Outcome::Invalid, *problem};

  std::vector<Json> next = automations_;
  if (stored)
    next[at] = automation;
  else
    next.push_back(automation);
  return commit(std::move(next));
}

// Writes `next` to a temporary file and renames it over the old one, so a crash
// never leaves half a file, then makes it the current list. Called with the
// mutex held.
StoreResult AutomationStore::commit(std::vector<Json> next) {
  if (!dataDir_.empty()) {
    const fs::path folder(dataDir_);
    const fs::path file = folder / kFileName;
    std::error_code error;
    fs::create_directories(folder, error);
    std::ofstream out(folder / kTempName, std::ios::trunc);
    out << documentOf(next).dump();
    out.close();  // flushes, so a full disk shows as a failure here
    if (!out.fail()) fs::rename(folder / kTempName, file, error);
    if (out.fail() || error) {
      fs::remove(folder / kTempName, error);
      return {Outcome::NotSaved,
              {"", "Could not write " + file.string() + "."}};
    }
  }
  automations_ = std::move(next);
  return {Outcome::Done, {}};
}

}  // namespace mitty
