#pragma once
// Memory, in three kinds:
//   facts    things learned about the player (picked from the talk by the LLM)
//   tally    for which action the character was praised / scolded / watched (counts)
//   history  the last few lines of talk (context for the LLM)
// Passing everything to the LLM every time would be slow, so only the facts close to the
// current talk and the newest ones are passed.

#include <array>
#include <string>
#include <vector>

#include "devibe/companion/defs.h"

namespace devibe::companion {

struct Fact {
  std::string text;
  int turn = 0;
};
struct HistoryLine {
  std::string role;  // "user" or "assistant"
  std::string text;
};

class Memory {
 public:
  static constexpr std::size_t kMaxFacts = 40;
  static constexpr std::size_t kMaxHistory = 8;
  static constexpr int kTallyKinds = 3;  // 0 praised, 1 scolded, 2 watched

  std::vector<Fact> facts;
  std::array<int, kActionCount * kTallyKinds> tally{};
  std::vector<HistoryLine> history;

  // How alike two texts are, by pairs of letters (Japanese has no spaces between words).
  static float similarity(const std::string& a, const std::string& b);
  // The share of kanji / katakana letters two texts have in common: "猫が好き" and "猫をなでた"
  // share no pair of letters, but are about the same thing.
  static float keywordOverlap(const std::string& a, const std::string& b);
  // True when `fact` is rooted in `source` (what the player really said).
  static bool grounded(const std::string& fact, const std::string& source);

  // Remembers a fact. One that is almost the same only replaces the wording. True when it is new.
  bool addFact(const std::string& text, int turn);
  // Facts close to `query` and new ones, `count` at most.
  std::vector<std::string> recall(const std::string& query, int turn, std::size_t count = 4) const;
  void noteFeedback(int action, float playerReward);
  int tallyCount(int action, int kind) const { return tally[static_cast<std::size_t>(action * kTallyKinds + kind)]; }
  // "often praised for ... / often scolded for ..." as short Japanese lines (for the LLM).
  std::string tallySummary() const;
  void addHistory(const std::string& role, const std::string& text);
};

}  // namespace devibe::companion
