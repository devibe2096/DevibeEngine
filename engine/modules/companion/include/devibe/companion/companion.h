#pragma once
// The "inside" of a character that talks through an LLM and whose behavior grows by
// reinforcement learning. It has no looks: the game reads events and draws what it likes.
//
//   1. nextAction()        the character picks something to do by itself and tells about it
//   2. react() / say()     the player's reaction; it becomes the reward the character learns from
//   3. update() + takeEvents()   every frame
//
//   Idle --nextAction()--> Acting (tells what it did) --> AwaitReaction
//        --react() / say()--> Replying (answers) --> Idle
//   say() while Idle is plain talk: it changes mood and bond, not what the character learned.
//
// The same part exists for Godot (KokoroCompanion). Both read the same save file.

#include <memory>
#include <string>
#include <vector>

#include "devibe/companion/brain.h"
#include "devibe/companion/llm_client.h"
#include "devibe/companion/memory.h"
#include "devibe/companion/persona.h"

namespace devibe::companion {

struct FeedbackInfo {
  int turn = 0;
  int action = 0;
  float player = 0.0f;     // the player's reaction, -1..1
  float intrinsic = 0.0f;  // the body's own reward
  float total = 0.0f;
  Traits deltas{};         // how each trait moved
  std::string source;      // "button" or "chat"
  std::string text;        // what the player said (chat)
  float td = 0.0f;
};

struct CompanionEvent {
  enum class Kind {
    ActionStarted,  // action
    LineStarted,    // text = "act" / "react" / "chat"
    LineDelta,      // text = the line so far
    LineFinished,   // text = the whole line, flag = written by the LLM
    Feedback,       // info
    MemoryAdded,    // text
    StateChanged,
    LlmStatus,      // flag = online, text = detail
    WaitStage,      // stage
  } kind = Kind::StateChanged;
  int action = -1;
  std::string text;
  bool flag = false;
  FeedbackInfo info;
  LlmStage stage = LlmStage::Idle;
};

class Companion {
 public:
  enum class Phase : int { Idle = 0, Acting, AwaitReaction, Replying };
  static constexpr std::size_t kMaxLog = 30;

  // seed 0: different every run. Another value: the same upbringing every time (tests).
  explicit Companion(std::uint64_t seed = 0);
  ~Companion();

  std::string name = "ルミ";
  std::string playerName = "あなた";
  std::string savePath;  // empty: do not save
  bool useLlm = true;

  // Starts the LLM connection (and checks it). Without this call the built-in lines are used.
  void startLlm(const std::string& endpoint, const std::string& model);
  // Call every frame: takes what the LLM sent and finishes built-in lines.
  void update();
  std::vector<CompanionEvent> takeEvents();

  int nextAction();           // the chosen action, or -1 when it cannot act now
  void react(float value);    // kPraise / kWatch / kScold
  void say(const std::string& text);
  void resetAll();            // start the upbringing over (also deletes the save file)

  bool busy() const { return phase_ == Phase::Acting || phase_ == Phase::Replying; }
  bool canAct() const { return phase_ == Phase::Idle; }
  bool canReact() const { return phase_ == Phase::AwaitReaction; }
  bool canSay() const { return phase_ == Phase::Idle || phase_ == Phase::AwaitReaction; }
  Phase phase() const { return phase_; }
  int turn() const { return turn_; }
  int pendingAction() const { return pendingAction_; }
  int lastAction() const { return lastAction_; }
  const std::string& lastLine() const { return lastLine_; }
  // What the character really did in its last action, with the player's name filled in.
  std::string deedText() const;
  ActionProbs actionProbs() const;
  const std::vector<FeedbackInfo>& learningLog() const { return log_; }
  const LlmClient* llm() const { return llm_.get(); }
  bool llmOnline() const { return llm_ && llm_->online(); }

  std::string toJsonText() const;
  bool fromJsonText(const std::string& text);
  bool save() const;
  bool load();

  Brain brain;
  Persona persona;
  Memory memory;

 private:
  void beginLine(const std::string& kind, const std::string& userText, bool chat, const std::string& query,
                 const std::string& extraSystem = {});
  void finishLineOffline();
  void finishLine(const std::string& text, bool fromLlm, float tone, const std::string& remember);
  void applyFeedback(float playerReward, const std::string& source, const std::string& text);
  void emit(CompanionEvent::Kind kind, std::string text = {}, bool flag = false, int action = -1);

  std::uint64_t seed_ = 0;
  std::unique_ptr<LlmClient> llm_;
  std::string endpoint_, model_;
  Phase phase_ = Phase::Idle;
  int turn_ = 0;
  int pendingAction_ = -1;
  std::string pendingDeed_;
  int lastAction_ = -1;
  std::vector<int> recent_;
  std::vector<FeedbackInfo> log_;
  int pendingState_ = 0;
  float pendingIntrinsic_ = 0.0f;
  std::string lineKind_, chatText_, lastLine_;
  bool offlineLineDue_ = false;
  Rng rng_;
  std::vector<CompanionEvent> events_;
};

}  // namespace devibe::companion
