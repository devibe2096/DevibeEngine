#pragma once
// What the companion's sample screen shows, and how it is laid out and drawn. The runner
// (companion_nodes.cpp) fills a StageView from the Companion's events; drawStage() paints it with
// shapes only (no picture files).

#include <array>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/companion/companion.h"
#include "devibe/nodes/canvas_items.h"

namespace devibe::companion {

// A bar that slides to its value and shows the change ("+5") for a while.
struct Bar {
  float value = 0.0f, shown = 0.0f, delta = 0.0f, flash = 0.0f;
  bool has = false;
  void set(float v, bool showChange);
  void tick(float dt);
};

// A small tag that rises above the character and fades ("やんちゃ −6", "おぼえた: ...").
struct Chip {
  std::string text;
  glm::vec4 color{1.0f};
  float age = 0.0f, life = 2.4f;
  int slot = 0;  // -1: the "remembered" tag at the top left of the room
};

struct Sparkle {
  glm::vec2 pos{0.0f}, vel{0.0f};
  float age = 0.0f, life = 1.0f;
  glm::vec4 color{1.0f};
};

enum ButtonId : int { BtnPraise = 0, BtnWatch, BtnScold, BtnNext, BtnTalk, BtnStatus, BtnReset, BtnConfirmCancel, BtnConfirmOk, BtnCount };

struct LogLine {
  std::string text;
  int tone = 0;  // 1 praised, -1 scolded, 0 watched
};

struct StageView {
  static constexpr int kListLines = 4;

  std::string name = "ルミ", playerName = "あなた";
  int turn = 0;

  // the speech bubble
  std::string target;    // the whole line so far
  float shown = 0.0f;    // letters shown (typed out one by one)
  std::string actionText, playerLine, metaText;
  // the waiting mark: a turning mark, the stage, the seconds so far
  bool waiting = false;
  float waitElapsed = 0.0f;
  LlmStage waitStage = LlmStage::Connecting;

  std::string hint;
  std::string statusText = "LLM を さがしています";
  int statusKind = 0;  // 0 checking, 1 online, 2 offline, 3 switched off

  std::array<Bar, kTraitCount> traits;
  std::array<Bar, kActionCount> probs;
  std::array<Bar, 4> needs;  // mood, energy, loneliness, bond
  int highlightAction = -1;
  std::vector<std::string> memoryLines;
  std::vector<LogLine> logLines;

  bool canReact = false, canAct = true, canSay = true;
  int hover = -1;
  std::u32string input;
  bool confirm = false;
  // Canvas units at the bottom that something else covers (the editor's play bar and status line).
  float bottomInset = 0.0f;

  // the character
  float time = 0.0f;
  float mood = 0.6f, energy = 0.8f;
  int action = -1;
  bool speaking = false;
  float blink = 0.0f, blinkWait = 2.5f;
  float pulse = 0.0f, pulseKind = 0.0f;  // just praised (+) / scolded (-)
  std::vector<Sparkle> sparkles;
  std::vector<Chip> chips;
  Rng rng{20261216};

  void tick(float dt);
  void reactPulse(float value, glm::vec2 center);
};

struct StageLayout {
  glm::vec2 viewport{1280.0f, 720.0f};
  nodes::CanvasRect side, stage, bubble, needs, controls, input, confirmPanel;
  std::array<nodes::CanvasRect, BtnCount> buttons;
  glm::vec2 lumi{0.0f};  // where the character floats (its feet)
  float floorY = 0.0f;
};

StageLayout computeLayout(glm::vec2 viewport, float bottomInset = 0.0f);
bool buttonEnabled(const StageView& view, int button);
void drawStage(const StageView& view, const StageLayout& layout, nodes::CanvasPainter& painter);

// Words for a reaction value: "ほめた" / "しかった" / "みまもった", and "+0.8" / "−0.5" / "0".
const char* reactionWord(float player);
const char* toneWord(float player);
std::string signedText(float value);
std::string pointsText(int points);

}  // namespace devibe::companion
