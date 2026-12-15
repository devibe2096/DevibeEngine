// The companion module (engine/modules/companion): the same checks as the Godot version
// (KokoroCompanion/tests/run_tests.gd), so both behave the same.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "devibe/companion/brain.h"
#include "devibe/companion/companion.h"
#include "devibe/companion/lines.h"
#include "devibe/companion/memory.h"
#include "devibe/companion/persona.h"
#include "devibe/companion/text.h"
#include "test_framework.h"

using namespace devibe::companion;

namespace {

bool contains(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

struct Raised {
  ActionProbs share{};  // how often each action was done in the last 100 turns
  Traits traits{};
};

// Raises a character with a pretend player: reactor(action) is the reaction (-1..1).
Raised raise(std::uint64_t seed, int turns, const std::function<float(int)>& reactor) {
  Brain brain(seed);
  Persona persona;
  std::vector<int> recent;
  std::array<int, kActionCount> counts{};
  for (int i = 0; i < turns; ++i) {
    const int state = persona.state();
    int action = brain.choose(state, persona.traits, recent);
    if (persona.exhausted()) action = Rest;
    const float intrinsic = persona.applyAction(action);
    const float player = reactor(action);
    persona.applyFeedback(action, player);
    brain.learn(state, action, std::clamp(player + intrinsic, -1.5f, 1.5f), persona.state());
    recent.push_back(action);
    if (recent.size() > 3) recent.erase(recent.begin());
    if (i >= turns - 100) ++counts[static_cast<std::size_t>(action)];
  }
  Raised out;
  for (std::size_t a = 0; a < counts.size(); ++a) out.share[a] = static_cast<float>(counts[a]) / 100.0f;
  out.traits = persona.traits;
  return out;
}

int dominant(const Raised& r) {
  int best = 0;
  for (int t = 0; t < kTraitCount; ++t)
    if (r.traits[static_cast<std::size_t>(t)] > r.traits[static_cast<std::size_t>(best)]) best = t;
  return best;
}

void describe(const char* label, const Raised& r) {
  std::printf("  %s\n    actions:", label);
  for (int a = 0; a < kActionCount; ++a) std::printf(" %s %d%%", kActionKeys[static_cast<std::size_t>(a)], static_cast<int>(std::lround(r.share[static_cast<std::size_t>(a)] * 100.0f)));
  std::printf("\n    traits: ");
  for (int t = 0; t < kTraitCount; ++t) std::printf(" %s %d", kTraitKeys[static_cast<std::size_t>(t)], static_cast<int>(std::lround(r.traits[static_cast<std::size_t>(t)] * 100.0f)));
  std::printf("\n");
}

// Runs update() until the companion is no longer busy (built-in lines finish on the next update).
void settle(Companion& c) {
  for (int i = 0; i < 4 && c.busy(); ++i) c.update();
}

}  // namespace

TEST_CASE(brain_learns) {
  Brain brain(7);
  static_assert(kStateCount == 18, "mood 3 x energy 3 x loneliness 2");
  CHECK(Brain::stateIndex(0.0f, 0.0f, 0.0f) == 0);
  CHECK(Brain::stateIndex(1.0f, 1.0f, 1.0f) == 17);
  const Traits even{0.5f, 0.5f, 0.5f, 0.5f, 0.5f};
  ActionProbs probs = brain.actionProbs(3, even, {});
  float total = 0.0f;
  for (float p : probs) total += p;
  CHECK_NEAR(total, 1.0, 0.001);
  CHECK_NEAR(probs[0], 1.0 / 7.0, 0.001);
  // one step: 0 + 0.3 * (1 + 0.5 * 0 - 0) = 0.3 in the table, 0.15 in the habit
  CHECK_NEAR(brain.learn(3, Study, 1.0f, 4), 1.0, 0.0001);
  CHECK_NEAR(brain.value(3, Study), 0.45, 0.0001);
  CHECK_NEAR(brain.value(9, Study), 0.15, 0.0001);  // other situations get the habit part
  probs = brain.actionProbs(3, even, {});
  CHECK(probs[Study] > probs[Prank]);
  const Traits naughty{0.5f, 0.5f, 0.5f, 1.0f, 0.5f};
  probs = Brain(7).actionProbs(3, naughty, {});
  CHECK(probs[Prank] > probs[Study]);
  probs = Brain(7).actionProbs(3, even, {Play, Play});
  CHECK(probs[Play] < probs[Rest]);  // the same thing again is less likely
  CHECK(Brain::temperature(1.0f) > Brain::temperature(0.0f));
}

TEST_CASE(persona_moves_with_feedback) {
  Persona p;
  p.energy = 0.2f;
  CHECK_NEAR(p.applyAction(Rest), 0.3, 0.0001);
  CHECK_NEAR(p.energy, 0.6, 0.0001);
  p.energy = 0.2f;
  CHECK_NEAR(p.applyAction(Explore), -0.3, 0.0001);
  const float before = p.traits[Mischief];
  const Traits deltas = p.applyFeedback(Prank, -1.0f);
  CHECK_NEAR(deltas[Mischief], -0.032, 0.0001);
  CHECK_NEAR(p.traits[Mischief], before - 0.032f, 0.0001);
  CHECK(deltas[Calm] > 0.0f);
  const float bond = p.bond;
  p.applyFeedback(Study, 1.0f);
  CHECK(p.bond > bond);
  for (int i = 0; i < 100; ++i) p.applyFeedback(Study, 1.0f);
  CHECK(p.traits[Diligence] >= 0.85f && p.traits[Diligence] <= 1.0f);
  CHECK(p.traits[Curiosity] < p.traits[Diligence] - 0.1f);  // a small link does not grow as far
  for (int i = 0; i < 200; ++i) p.applyFeedback(Rest, 0.0f);
  CHECK_NEAR(p.traits[Diligence], 0.4, 0.05);  // back to ordinary without attention
  for (int i = 0; i < 100; ++i) p.applyFeedback(Study, 1.0f);
  CHECK(p.dominantTrait() == Diligence);
  Persona tired;
  tired.energy = 0.03f;
  CHECK(tired.exhausted());
}

TEST_CASE(memory_remembers) {
  Memory m;
  CHECK(m.addFact("あなたは猫が好き", 1));
  CHECK(!m.addFact("あなたは猫が好き。", 2));  // almost the same: not added twice
  CHECK(m.facts.size() == 1);
  m.addFact("あなたの誕生日は三月", 3);
  m.addFact("あなたは朝が苦手", 4);
  const auto recalled = m.recall("猫をなでてきたよ", 5, 1);
  CHECK(recalled.size() == 1 && contains(recalled[0], "猫"));
  for (int i = 0; i < 60; ++i) m.addFact("べつべつの記憶 その" + std::to_string(i * 37) + " ばんめ", 10 + i);
  CHECK(m.facts.size() <= Memory::kMaxFacts);
  CHECK(Memory::grounded("あなたは ミケという猫を飼っている", "ミケっていう猫を飼ってるんだ"));
  CHECK(!Memory::grounded("あなたは 今日 お仕事でした", "すごいね、えらいよ！ありがとう。"));
  m.noteFeedback(Study, 1.0f);
  m.noteFeedback(Study, 1.0f);
  m.noteFeedback(Prank, -1.0f);
  m.noteFeedback(Prank, -0.8f);
  const std::string summary = m.tallySummary();
  CHECK(contains(summary, "べんきょう") && contains(summary, "いたずら"));
  for (int i = 0; i < 20; ++i) m.addHistory("user", "こんにちは");
  CHECK(m.history.size() == Memory::kMaxHistory);
}

TEST_CASE(lines_and_text) {
  CHECK(extractPartialReply("{\"reply\": \"にゃんこ！かわ") == "にゃんこ！かわ");
  CHECK(extractPartialReply("{\"reply\":\"a\\\"b\\nc\",\"tone\":1}") == "a\"b\nc");
  CHECK(extractPartialReply("{\"rep").empty());
  CHECK(extractPartialReply("{\"reply\": \"\\u3042\\u30") == "あ");
  CHECK(extractPartialReply("{\"tone\": 0.8, \"reply\": \"えへへ") == "えへへ");
  // a Japanese letter cut in the middle of its bytes is left out
  const std::string cut = std::string("{\"reply\": \"あ") + "\xE3\x81";
  CHECK(extractPartialReply(cut) == "あ");
  CHECK(guessTone("えらいね、ありがとう") > 0.5f);
  CHECK(guessTone("こら！だめでしょ") < -0.5f);
  CHECK_NEAR(guessTone("今日は雨だね"), 0.0, 0.0001);
  CHECK(settleTone(0.0f, "こら！だめでしょ") < -0.3f);  // the LLM said 0: the words decide
  CHECK_NEAR(settleTone(0.8f, "こら"), 0.8, 0.0001);    // the LLM's answer wins when it has one
  Persona p;
  p.traits[Mischief] = 0.9f;
  Memory m;
  m.addFact("あなたは猫が好き", 1);
  const std::string prompt = systemPrompt("ルミ", "あなた", p, m, "猫", 2);
  CHECK(contains(prompt, "やんちゃ") && contains(prompt, "にしし"));
  CHECK(contains(prompt, "猫が好き"));
  CHECK(letterCount("ルミは 3さい") == 7);
  CHECK(leftLetters("こんにちは", 2) == "こん");
  CHECK(toUtf8(toCodepoints("灯りの精")) == "灯りの精");
}

TEST_CASE(upbringing_changes_behavior_and_personality) {
  const Raised a = raise(11, 300, [](int action) { return action == Study || action == Help ? 1.0f : action == Prank ? -1.0f : 0.0f; });
  const Raised b = raise(11, 300, [](int action) { return action == Prank || action == Play ? 1.0f : action == Study ? -0.5f : 0.0f; });
  const Raised c = raise(11, 300, [](int action) { return action == Cuddle ? 1.0f : 0.0f; });
  const Raised d = raise(11, 300, [](int) { return 0.0f; });
  describe("praises study and help", a);
  describe("enjoys pranks and play", b);
  describe("pets when cuddled", c);
  describe("says nothing", d);
  CHECK(a.share[Study] + a.share[Help] >= 0.55f);
  CHECK(a.share[Prank] <= 0.05f);
  CHECK(a.traits[Diligence] >= 0.7f);
  CHECK(dominant(a) == Diligence);
  CHECK(a.traits[Mischief] <= 0.45f);
  CHECK(b.share[Prank] + b.share[Play] >= 0.55f);
  CHECK(b.traits[Mischief] >= 0.7f);
  CHECK(dominant(b) == Mischief);
  CHECK(b.traits[Diligence] <= 0.4f);
  CHECK(c.share[Cuddle] >= 0.3f);
  CHECK(c.traits[Affection] >= 0.7f);
  CHECK(dominant(c) == Affection);
  for (float t : d.traits) CHECK_NEAR(t, 0.4, 0.0001);  // nobody reacts: the personality stays
  CHECK(d.share[Rest] > 0.0f);                          // it still rests when tired
}

TEST_CASE(talk_flow_without_llm) {
  Companion c(5);
  c.useLlm = false;
  CHECK(c.canAct());
  const int action = c.nextAction();
  CHECK(action >= 0 && action < kActionCount);
  CHECK(c.phase() == Companion::Phase::Acting);
  CHECK(c.nextAction() == -1);  // not while it is telling what it did
  settle(c);
  CHECK(!c.lastLine().empty());
  CHECK(c.canReact());
  float before = 0.0f, after = 0.0f;
  for (float t : c.persona.traits) before += t;
  c.react(kPraise);
  CHECK(c.learningLog().size() == 1 && c.learningLog()[0].action == action);
  CHECK_NEAR(c.learningLog()[0].player, 1.0, 0.0001);
  for (float t : c.persona.traits) after += t;
  CHECK(after > before);
  settle(c);
  CHECK(c.canAct() && c.pendingAction() == -1);

  // words while it waits for a reaction: their tone is the reward
  const int second = c.nextAction();
  settle(c);
  c.say("こら！だめでしょ");
  settle(c);
  CHECK(c.learningLog().size() == 2 && c.learningLog()[1].player < 0.0f);
  CHECK(c.learningLog()[1].source == "chat");
  CHECK(c.memory.tallyCount(second, 1) == 1);

  // plain talk does not teach the action anything
  c.say("今日は いい天気だね");
  settle(c);
  CHECK(c.learningLog().size() == 2);
  CHECK(c.memory.history.size() >= 4);

  // the events tell the game what to show
  c.takeEvents();
  c.nextAction();
  settle(c);
  bool started = false, lineStarted = false, lineFinished = false;
  for (const CompanionEvent& e : c.takeEvents()) {
    started = started || e.kind == CompanionEvent::Kind::ActionStarted;
    lineStarted = lineStarted || (e.kind == CompanionEvent::Kind::LineStarted && e.text == "act");
    lineFinished = lineFinished || (e.kind == CompanionEvent::Kind::LineFinished && !e.flag && !e.text.empty());
  }
  CHECK(started && lineStarted && lineFinished);
}

TEST_CASE(save_file_round_trip_and_godot_format) {
  Companion a(3);
  a.useLlm = false;
  a.persona.traits[Curiosity] = 0.83f;
  a.persona.bond = 0.55f;
  a.brain.learn(4, Explore, 1.0f, 5);
  a.memory.addFact("あなたは猫が好き", 3);
  a.memory.noteFeedback(Explore, 1.0f);
  a.nextAction();
  settle(a);
  a.react(kPraise);
  settle(a);
  Companion b(9);
  CHECK(b.fromJsonText(a.toJsonText()));
  CHECK(b.turn() == 1);
  CHECK(b.persona.traits[Curiosity] > 0.8f);
  CHECK_NEAR(b.persona.bond, a.persona.bond, 0.0001);
  CHECK_NEAR(b.brain.value(4, Explore), a.brain.value(4, Explore), 0.0001);
  CHECK(b.memory.facts.size() == 1 && b.memory.tallyCount(Explore, 0) >= 1);
  CHECK(b.learningLog().size() == 1);
  CHECK(!b.fromJsonText("{\"format\": \"other\"}"));
  CHECK(!b.fromJsonText("not json"));

  // a save written by the Godot version (numbers are all written as decimals there)
  const char* godot =
      "{\"format\":\"kokoro-companion\",\"version\":1.0,\"name\":\"ルミ\",\"player_name\":\"あなた\",\"turn\":12.0,"
      "\"persona\":{\"traits\":{\"affection\":0.4,\"curiosity\":0.83,\"diligence\":0.4,\"mischief\":0.9,\"calm\":0.2},"
      "\"mood\":0.7,\"energy\":0.5,\"loneliness\":0.1,\"bond\":0.55},"
      "\"memory\":{\"facts\":[{\"text\":\"あなたは ミケという猫を飼っている\",\"turn\":3.0}],\"history\":[]},"
      "\"recent_actions\":[5.0,1.0],\"last_action\":1.0,\"log\":[]}";
  Companion g(1);
  CHECK(g.fromJsonText(godot));
  CHECK(g.turn() == 12);
  CHECK_NEAR(g.persona.traits[Mischief], 0.9, 0.0001);
  CHECK(g.persona.dominantTrait() == Mischief);
  CHECK(g.memory.facts.size() == 1 && g.lastAction() == Play);
}
