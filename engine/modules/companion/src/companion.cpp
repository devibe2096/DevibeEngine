#include "devibe/companion/companion.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "devibe/companion/lines.h"
#include "devibe/companion/text.h"

namespace devibe::companion {

using nlohmann::json;

namespace {

constexpr const char* kSaveFormat = "kokoro-companion";
constexpr int kSaveVersion = 1;
constexpr std::size_t kRecentActions = 3;

std::filesystem::path utf8Path(const std::string& s) {
  return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

}  // namespace

Companion::Companion(std::uint64_t seed) : brain(seed), seed_(seed), rng_(seed == 0 ? 0 : seed + 1) {}

Companion::~Companion() = default;

void Companion::startLlm(const std::string& endpoint, const std::string& model) {
  endpoint_ = endpoint;
  model_ = model;
  llm_.reset();
  if (!useLlm) return;
  llm_ = std::make_unique<LlmClient>();
  llm_->endpoint = endpoint;
  llm_->model = model;
  llm_->check();
}

void Companion::emit(CompanionEvent::Kind kind, std::string text, bool flag, int action) {
  CompanionEvent e;
  e.kind = kind;
  e.text = std::move(text);
  e.flag = flag;
  e.action = action;
  events_.push_back(std::move(e));
}

std::vector<CompanionEvent> Companion::takeEvents() {
  std::vector<CompanionEvent> out;
  out.swap(events_);
  return out;
}

std::string Companion::deedText() const { return replaceAll(pendingDeed_, "{p}", playerName); }

ActionProbs Companion::actionProbs() const { return brain.actionProbs(persona.state(), persona.traits, recent_); }

void Companion::update() {
  if (llm_) {
    for (LlmEvent& e : llm_->poll()) {
      switch (e.kind) {
        case LlmEvent::Kind::Status:
          emit(CompanionEvent::Kind::LlmStatus, e.text, e.online);
          break;
        case LlmEvent::Kind::Stage: {
          CompanionEvent out;
          out.kind = CompanionEvent::Kind::WaitStage;
          out.stage = e.stage;
          events_.push_back(std::move(out));
          break;
        }
        case LlmEvent::Kind::Delta:
          if (busy()) emit(CompanionEvent::Kind::LineDelta, e.text);
          break;
        case LlmEvent::Kind::Finished:
          if (!busy()) break;
          if (!e.result.ok) {
            finishLineOffline();  // the LLM failed in the middle: the talk goes on with built-in lines
          } else {
            float tone = e.result.tone;
            if (lineKind_ == "chat") tone = settleTone(tone, chatText_);
            finishLine(e.result.reply, true, tone, e.result.remember);
          }
          break;
      }
    }
  }
  if (offlineLineDue_) {
    offlineLineDue_ = false;
    finishLineOffline();
  }
}

int Companion::nextAction() {
  if (!canAct()) return -1;
  ++turn_;
  pendingState_ = persona.state();
  int action = brain.choose(pendingState_, persona.traits, recent_);
  if (persona.exhausted()) action = Rest;
  pendingIntrinsic_ = persona.applyAction(action);
  pendingAction_ = action;
  pendingDeed_ = pickDeed(action, rng_);
  lastAction_ = action;
  recent_.push_back(action);
  while (recent_.size() > kRecentActions) recent_.erase(recent_.begin());
  phase_ = Phase::Acting;
  emit(CompanionEvent::Kind::ActionStarted, {}, false, action);
  emit(CompanionEvent::Kind::StateChanged);
  beginLine("act", actRequest(name, action, pendingDeed_), false, pendingDeed_);
  return action;
}

void Companion::react(float value) {
  if (!canReact()) return;
  const int action = pendingAction_;
  const float v = std::clamp(value, -1.0f, 1.0f);
  applyFeedback(v, "button", {});
  phase_ = Phase::Replying;
  emit(CompanionEvent::Kind::StateChanged);
  beginLine("react", reactRequest(name, action, pendingDeed_, v), false, pendingDeed_);
}

void Companion::say(const std::string& text) {
  const std::string clean = trim(text);
  if (clean.empty() || !canSay()) return;
  chatText_ = clean;
  phase_ = Phase::Replying;
  emit(CompanionEvent::Kind::StateChanged);
  beginLine("chat", clean, true, clean, chatRules(name, playerName, pendingAction_, pendingDeed_));
}

void Companion::resetAll() {
  const bool hadLlm = llm_ != nullptr;
  llm_.reset();  // gives up a request that is still running
  brain = Brain(seed_);
  persona = Persona();
  memory = Memory();
  rng_.reseed(seed_ == 0 ? 0 : seed_ + 1);
  phase_ = Phase::Idle;
  turn_ = 0;
  pendingAction_ = lastAction_ = -1;
  pendingDeed_.clear();
  recent_.clear();
  log_.clear();
  lastLine_.clear();
  offlineLineDue_ = false;
  if (!savePath.empty()) {
    std::error_code ec;
    std::filesystem::remove(utf8Path(savePath), ec);
  }
  if (hadLlm) startLlm(endpoint_, model_);
  emit(CompanionEvent::Kind::StateChanged);
}

void Companion::beginLine(const std::string& kind, const std::string& userText, bool chat, const std::string& query,
                          const std::string& extraSystem) {
  lineKind_ = kind;
  emit(CompanionEvent::Kind::LineStarted, kind);
  if (useLlm && llm_ && llm_->online()) {
    std::string system = systemPrompt(name, playerName, persona, memory, query, turn_);
    if (!extraSystem.empty()) system += "\n\n" + extraSystem;
    std::vector<ChatMessage> messages;
    messages.push_back({"system", system});
    for (const HistoryLine& h : memory.history) messages.push_back({h.role, h.text});
    messages.push_back({"user", userText});
    llm_->request(std::move(messages), chat, kind);
  } else {
    offlineLineDue_ = true;  // finished on the next update(), so the caller sees "busy" in between
  }
}

void Companion::finishLineOffline() {
  std::string text;
  float tone = 0.0f;
  if (lineKind_ == "act") {
    text = fallbackAct(playerName, pendingAction_, pendingDeed_);
  } else if (lineKind_ == "react") {
    text = fallbackReact(name, log_.empty() ? 0.0f : log_.back().player, rng_);
  } else {
    tone = guessTone(chatText_);
    text = fallbackChat(name, tone, rng_);
  }
  finishLine(text, false, tone, {});
}

void Companion::finishLine(const std::string& text, bool fromLlm, float tone, const std::string& remember) {
  if (lineKind_ == "act") {
    memory.addHistory("assistant", text);
    phase_ = Phase::AwaitReaction;
  } else if (lineKind_ == "react") {
    memory.addHistory("assistant", text);
    phase_ = Phase::Idle;
  } else {
    memory.addHistory("user", chatText_);
    memory.addHistory("assistant", text);
    if (std::abs(tone) < kToneDeadzone) tone = 0.0f;
    if (pendingAction_ >= 0) applyFeedback(tone, "chat", chatText_);
    else persona.applyAttention(tone);
    // a "memory" that is not in the player's words is the LLM's own idea: do not keep it
    if (Memory::grounded(remember, chatText_) && memory.addFact(remember, turn_)) emit(CompanionEvent::Kind::MemoryAdded, trim(remember));
    phase_ = Phase::Idle;
  }
  lastLine_ = text;
  emit(CompanionEvent::Kind::LineFinished, text, fromLlm);
  emit(CompanionEvent::Kind::StateChanged);
  save();
}

void Companion::applyFeedback(float playerReward, const std::string& source, const std::string& text) {
  const int action = pendingAction_;
  if (action < 0) return;
  FeedbackInfo info;
  info.turn = turn_;
  info.action = action;
  info.player = playerReward;
  info.intrinsic = pendingIntrinsic_;
  info.deltas = persona.applyFeedback(action, playerReward);
  info.total = std::clamp(playerReward + pendingIntrinsic_, -1.5f, 1.5f);
  info.td = brain.learn(pendingState_, action, info.total, persona.state());
  info.source = source;
  info.text = text;
  memory.noteFeedback(action, playerReward);
  log_.push_back(info);
  while (log_.size() > kMaxLog) log_.erase(log_.begin());
  pendingAction_ = -1;
  CompanionEvent e;
  e.kind = CompanionEvent::Kind::Feedback;
  e.info = info;
  e.action = action;
  events_.push_back(std::move(e));
}

std::string Companion::toJsonText() const {
  json traits = json::object();
  for (int t = 0; t < kTraitCount; ++t) traits[kTraitKeys[static_cast<std::size_t>(t)]] = persona.traits[static_cast<std::size_t>(t)];
  json facts = json::array();
  for (const Fact& f : memory.facts) facts.push_back({{"text", f.text}, {"turn", f.turn}});
  json history = json::array();
  for (const HistoryLine& h : memory.history) history.push_back({{"role", h.role}, {"text", h.text}});
  json log = json::array();
  for (const FeedbackInfo& i : log_) {
    log.push_back({{"turn", i.turn}, {"action", i.action}, {"player", i.player}, {"intrinsic", i.intrinsic}, {"total", i.total},
                   {"deltas", i.deltas}, {"source", i.source}, {"text", i.text}, {"td", i.td}});
  }
  const json root = {
      {"format", kSaveFormat},
      {"version", kSaveVersion},
      {"name", name},
      {"player_name", playerName},
      {"turn", turn_},
      {"persona",
       {{"traits", traits}, {"mood", persona.mood}, {"energy", persona.energy}, {"loneliness", persona.loneliness}, {"bond", persona.bond}}},
      {"brain", {{"q", brain.q}, {"habit", brain.habit}}},
      {"memory", {{"facts", facts}, {"tally", memory.tally}, {"history", history}}},
      {"recent_actions", recent_},
      {"last_action", lastAction_},
      {"log", log},
  };
  return root.dump(1, '\t');
}

bool Companion::fromJsonText(const std::string& text) {
  const json root = json::parse(text, nullptr, false);
  if (!root.is_object() || root.value("format", std::string{}) != kSaveFormat) return false;
  auto number = [](const json& j, const char* key, float fallback) {
    return j.is_object() && j.contains(key) && j[key].is_number() ? j[key].get<float>() : fallback;
  };
  turn_ = static_cast<int>(number(root, "turn", 0.0f));
  const json p = root.value("persona", json::object());
  const json tr = p.value("traits", json::object());
  for (int t = 0; t < kTraitCount; ++t) {
    const auto i = static_cast<std::size_t>(t);
    persona.traits[i] = clamp01(number(tr, kTraitKeys[i], persona.traits[i]));
  }
  persona.mood = clamp01(number(p, "mood", persona.mood));
  persona.energy = clamp01(number(p, "energy", persona.energy));
  persona.loneliness = clamp01(number(p, "loneliness", persona.loneliness));
  persona.bond = clamp01(number(p, "bond", persona.bond));
  // A save with another number of actions (made before one was added) is not read: start fresh.
  const json b = root.value("brain", json::object());
  if (b.contains("q") && b["q"].is_array() && b["q"].size() == brain.q.size())
    for (std::size_t i = 0; i < brain.q.size(); ++i) brain.q[i] = b["q"][i].is_number() ? b["q"][i].get<float>() : 0.0f;
  if (b.contains("habit") && b["habit"].is_array() && b["habit"].size() == brain.habit.size())
    for (std::size_t i = 0; i < brain.habit.size(); ++i) brain.habit[i] = b["habit"][i].is_number() ? b["habit"][i].get<float>() : 0.0f;
  const json m = root.value("memory", json::object());
  memory.facts.clear();
  if (m.contains("facts") && m["facts"].is_array())
    for (const json& f : m["facts"])
      if (f.is_object() && f.contains("text") && f["text"].is_string())
        memory.facts.push_back({f["text"].get<std::string>(), static_cast<int>(number(f, "turn", 0.0f))});
  if (m.contains("tally") && m["tally"].is_array() && m["tally"].size() == memory.tally.size())
    for (std::size_t i = 0; i < memory.tally.size(); ++i) memory.tally[i] = m["tally"][i].is_number() ? static_cast<int>(m["tally"][i].get<float>()) : 0;
  memory.history.clear();
  if (m.contains("history") && m["history"].is_array())
    for (const json& h : m["history"])
      if (h.is_object() && h.contains("text") && h["text"].is_string())
        memory.history.push_back({h.value("role", std::string{"user"}), h["text"].get<std::string>()});
  recent_.clear();
  if (root.contains("recent_actions") && root["recent_actions"].is_array())
    for (const json& v : root["recent_actions"])
      if (v.is_number()) recent_.push_back(std::clamp(static_cast<int>(v.get<float>()), 0, kActionCount - 1));
  lastAction_ = static_cast<int>(number(root, "last_action", -1.0f));
  log_.clear();
  if (root.contains("log") && root["log"].is_array()) {
    for (const json& i : root["log"]) {
      if (!i.is_object()) continue;
      FeedbackInfo info;
      info.turn = static_cast<int>(number(i, "turn", 0.0f));
      info.action = std::clamp(static_cast<int>(number(i, "action", 0.0f)), 0, kActionCount - 1);
      info.player = number(i, "player", 0.0f);
      info.intrinsic = number(i, "intrinsic", 0.0f);
      info.total = number(i, "total", 0.0f);
      info.td = number(i, "td", 0.0f);
      info.source = i.value("source", std::string{});
      info.text = i.value("text", std::string{});
      if (i.contains("deltas") && i["deltas"].is_array())
        for (std::size_t t = 0; t < info.deltas.size() && t < i["deltas"].size(); ++t)
          if (i["deltas"][t].is_number()) info.deltas[t] = i["deltas"][t].get<float>();
      log_.push_back(std::move(info));
    }
  }
  // a turn that was waiting for a reaction when the game closed is dropped: start calm
  pendingAction_ = -1;
  phase_ = Phase::Idle;
  return true;
}

bool Companion::save() const {
  if (savePath.empty()) return false;
  const std::filesystem::path path = utf8Path(savePath);
  std::error_code ec;
  if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
  std::ofstream f(path, std::ios::binary);
  if (!f) return false;
  f << toJsonText();
  return static_cast<bool>(f);
}

bool Companion::load() {
  if (savePath.empty()) return false;
  std::ifstream f(utf8Path(savePath), std::ios::binary);
  if (!f) return false;
  std::stringstream text;
  text << f.rdbuf();
  if (!fromJsonText(text.str())) return false;
  emit(CompanionEvent::Kind::StateChanged);
  return true;
}

}  // namespace devibe::companion
