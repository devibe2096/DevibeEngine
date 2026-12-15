#include "devibe/companion/companion_nodes.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <thread>

#include "devibe/companion/text.h"
#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/class_db.h"
#include "devibe/nodes/transform.h"
#include "stage_view.h"

namespace devibe::companion {

using nodes::CanvasItems;
using nodes::CanvasItemType;
using nodes::CanvasPainter;
using nodes::CanvasRect;
using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::Node;
using nodes::prop;

namespace {

constexpr const char* kClass = "CompanionStage2D";
constexpr const char* kTraitProps[kTraitCount] = {"trait_affection", "trait_curiosity", "trait_diligence", "trait_mischief", "trait_calm"};

const glm::vec4 kChipColors[kTraitCount] = {
    {1.0f, 0.62f, 0.71f, 1.0f}, {0.5f, 0.83f, 1.0f, 1.0f}, {0.61f, 0.9f, 0.54f, 1.0f}, {1.0f, 0.7f, 0.36f, 1.0f}, {0.73f, 0.65f, 1.0f, 1.0f}};
const glm::vec4 kChipAmber{1.0f, 0.77f, 0.43f, 1.0f};

std::string greeting(const std::string& name) { return "はじめまして。" + name + "は " + name + "。ここで いっしょに くらすんだよね。"; }

// Sets a property only when it differs: every set bumps the node's revision.
void setIfChanged(Node& n, const char* name, int value) {
  if (n.getInt(name) != value) n.set(name, value);
}
void setIfChanged(Node& n, const char* name, bool value) {
  if (n.getBool(name) != value) n.set(name, value);
}
void setIfChanged(Node& n, const char* name, float value) {
  if (n.getFloat(name) != value) n.set(name, value);
}
void setIfChanged(Node& n, const char* name, const std::string& value) {
  if (n.getString(name) != value) n.set(name, value);
}

std::filesystem::path utf8Path(const std::string& s) {
  return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

}  // namespace

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists(kClass)) return;

  ClassInfo stage;
  stage.name = kClass;
  stage.parent = "Node2D";
  stage.labelJa = "育つキャラの舞台";
  stage.descriptionJa =
      "LLM で話し、強化学習で行動が育つキャラ（ルミ）の画面。プレイすると、ようすを見る → ほめる・しかる・ことばで こたえる、で性格と行動が変わる";
  stage.module = "companion";
  stage.properties = {
      prop("companion_name", std::string{"ルミ"}, "キャラの名前", "キャラ"),
      prop("player_name", std::string{"あなた"}, "プレイヤーの呼び方", "キャラ"),
      prop("use_llm", true, "LLM で話す（オフ: 内蔵の短いセリフ）", "LLM"),
      prop("endpoint", std::string{"http://127.0.0.1:11434"}, "つなぐ先（この PC の Ollama）", "LLM"),
      prop("model", std::string{"qwen3:8b"}, "モデルの名前", "LLM"),
      prop("autosave", true, "育ち方をセーブする", "セーブ"),
      prop("save_file", std::string{"saves/companion.json"}, "セーブの場所（プロジェクトから）", "セーブ"),
      prop("seed", 0, "乱数の種（0: 毎回ちがう）", "セーブ"),
      prop("turn", 0, "すごした回数（プレイ中に増える）", "状態"),
      prop("phase", 0, "段階（0 待ち・1 行動中・2 反応待ち・3 返事中）", "状態"),
      prop("last_action", -1, "さいごの行動（0 あまえる 〜 6 ひとやすみ）", "状態"),
      prop("last_line", std::string{}, "さいごのセリフ", "状態"),
      prop("llm_online", false, "LLM に つながっている", "状態"),
      prop("feedback_count", 0, "学んだ回数", "状態"),
      prop("memory_count", 0, "覚えたことの数", "状態"),
      prop("trait_affection", 0.4f, "あまえんぼ（0〜1）", "状態"),
      prop("trait_curiosity", 0.4f, "こうきしん（0〜1）", "状態"),
      prop("trait_diligence", 0.4f, "まじめ（0〜1）", "状態"),
      prop("trait_mischief", 0.4f, "やんちゃ（0〜1）", "状態"),
      prop("trait_calm", 0.4f, "おだやか（0〜1）", "状態"),
  };
  db.registerClass(stage);

  // The screen is laid out to the game's canvas, not to the node's own position: it is a whole
  // screen, and in play the canvas may be wider than 1280 (the window's shape).
  CanvasItems::instance().registerType(
      kClass, CanvasItemType{[](const Node&, const glm::mat3&, CanvasPainter& p) {
                               const glm::vec2 viewport = p.editorView ? nodes::kBaseViewport : CanvasItems::instance().viewport;
                               const StageView& view = CompanionRunner::instance().view();
                               drawStage(view, computeLayout(viewport, view.bottomInset), p);
                             },
                             [](const Node&) -> std::optional<CanvasRect> { return CanvasRect{glm::vec2{0.0f}, nodes::kBaseViewport}; }});
}

CompanionRunner& CompanionRunner::instance() {
  static CompanionRunner runner;
  return runner;
}

CompanionRunner::CompanionRunner() = default;
CompanionRunner::~CompanionRunner() = default;

const StageView& CompanionRunner::view() const {
  if (view_) return *view_;
  // the editor's 2D view: a still picture of how the screen starts
  if (!preview_) {
    preview_ = std::make_unique<StageView>();
    StageView& v = *preview_;
    v.target = greeting(v.name);
    v.shown = 1000.0f;
    v.hint = "プレイ（Tab）すると動きます。「ようすを見る」で ルミが じぶんで なにかを します。";
    v.statusText = "プレイで LLM に つなぎます";
    v.statusKind = 3;
    for (Bar& b : v.traits) b.set(0.4f, false);
    for (Bar& b : v.probs) b.set(1.0f / static_cast<float>(kActionCount), false);
    const float needs[4] = {0.6f, 0.8f, 0.3f, 0.2f};
    for (std::size_t i = 0; i < 4; ++i) v.needs[i].set(needs[i], false);
  }
  return *preview_;
}

void CompanionRunner::start(nodes::SceneTree& tree, const std::string& projectDir) {
  stop();
  const Node* stage = nullptr;
  for (const Node* n : tree.all())
    if (n->type() == kClass && nodes::isVisibleInTree(*n)) {
      stage = n;
      break;
    }
  if (!stage) return;
  node_ = stage->id();
  companion_ = std::make_unique<Companion>(static_cast<std::uint64_t>(std::max(stage->getInt("seed"), 0)));
  Companion& c = *companion_;
  c.name = stage->getString("companion_name");
  c.playerName = stage->getString("player_name");
  c.useLlm = stage->getBool("use_llm");
  if (stage->getBool("autosave") && !stage->getString("save_file").empty()) {
    std::filesystem::path path = utf8Path(stage->getString("save_file"));
    if (path.is_relative() && !projectDir.empty()) path = utf8Path(projectDir) / path;
    const std::u8string u8 = path.u8string();
    c.savePath.assign(reinterpret_cast<const char*>(u8.data()), u8.size());
    c.load();
  }
  if (c.useLlm) c.startLlm(stage->getString("endpoint"), stage->getString("model"));
  c.takeEvents();

  view_ = std::make_unique<StageView>();
  StageView& v = *view_;
  v.name = c.name;
  v.playerName = c.playerName;
  v.target = c.turn() == 0 ? greeting(c.name) : "おかえりなさい。" + c.name + "、まってたよ。";
  v.statusKind = c.useLlm ? 0 : 3;
  v.statusText = c.useLlm ? "LLM を さがしています" : "かんたん会話（LLM を使わない設定）";
  lastNote_.clear();
  backspaceHeld_ = 0.0f;
  refresh(false);
}

void CompanionRunner::stop() {
  companion_.reset();
  view_.reset();
  node_ = nodes::kNoNode;
}

void CompanionRunner::sayInput() {
  if (!companion_ || !view_) return;
  const std::string text = trim(toUtf8(view_->input));
  if (text.empty() || !companion_->canSay()) return;
  view_->input.clear();
  view_->playerLine = companion_->playerName + "「" + text + "」";
  companion_->say(text);
}

std::vector<std::string> CompanionRunner::step(nodes::SceneTree& tree, float dt, const StageInput& in) {
  std::vector<std::string> log;
  if (!companion_ || !view_) return log;
  Companion& c = *companion_;
  StageView& v = *view_;
  v.bottomInset = in.bottomInset;
  const StageLayout layout = computeLayout(CanvasItems::instance().viewport, v.bottomInset);

  // the mouse on the buttons
  v.hover = -1;
  for (int b = 0; b < BtnCount; ++b)
    if (buttonEnabled(v, b) && layout.buttons[static_cast<std::size_t>(b)].contains(in.pointer)) v.hover = b;
  if (in.pressed && v.hover >= 0) {
    switch (v.hover) {
      case BtnPraise: c.react(kPraise); break;
      case BtnWatch: c.react(kWatch); break;
      case BtnScold: c.react(kScold); break;
      case BtnNext: c.nextAction(); break;
      case BtnTalk: sayInput(); break;
      case BtnStatus:
        if (c.useLlm && c.llm() && !c.llm()->busy()) {
          const std::string endpoint = c.llm()->endpoint, model = c.llm()->model;  // copies: the client is made anew
          c.startLlm(endpoint, model);
          v.statusKind = 0;
          v.statusText = "LLM を さがしています";
        }
        break;
      case BtnReset: v.confirm = true; break;
      case BtnConfirmCancel: v.confirm = false; break;
      case BtnConfirmOk:
        v.confirm = false;
        c.resetAll();
        lastNote_.clear();
        v.action = -1;
        v.actionText.clear();
        v.playerLine.clear();
        v.metaText.clear();
        v.waiting = false;
        v.target = greeting(c.name);
        v.shown = 0.0f;
        if (c.useLlm) {
          v.statusKind = 0;
          v.statusText = "LLM を さがしています";
        }
        log.push_back("reset");
        break;
      default: break;
    }
  }

  // the keyboard: the text field is always ready
  if (!v.confirm) {
    for (char32_t ch : in.typed) {
      if (ch < 0x20 || ch == 0x7F) continue;
      if (ch == U' ' && v.input.empty()) {
        if (c.canAct()) c.nextAction();  // the space bar with an empty field: "see what she does"
        continue;
      }
      if (c.canSay() && v.input.size() < 120) v.input.push_back(ch);
    }
    // backspace: once on the press, then again and again while it is held
    bool erase = in.backspace;
    if (in.backspaceDown) {
      const float before = backspaceHeld_;
      backspaceHeld_ += dt;
      if (before >= 0.4f && std::floor(backspaceHeld_ / 0.05f) != std::floor(before / 0.05f)) erase = true;
    } else {
      backspaceHeld_ = 0.0f;
    }
    if (erase && !v.input.empty()) v.input.pop_back();
    if (in.enter) sayInput();
  }

  c.update();
  handleEvents(tree, log);
  v.speaking = v.shown < static_cast<float>(letterCount(v.target)) || (v.waiting && v.waitStage == LlmStage::Speaking);
  v.tick(dt);
  writeStatus(tree);
  return log;
}

void CompanionRunner::handleEvents(nodes::SceneTree& tree, std::vector<std::string>& log) {
  (void)tree;
  Companion& c = *companion_;
  StageView& v = *view_;
  const StageLayout layout = computeLayout(CanvasItems::instance().viewport, v.bottomInset);
  for (const CompanionEvent& e : c.takeEvents()) {
    switch (e.kind) {
      case CompanionEvent::Kind::ActionStarted:
        v.action = e.action;
        v.playerLine.clear();
        v.actionText = std::string(kActionLabels[static_cast<std::size_t>(e.action)]) + " ― " + c.deedText();
        log.push_back(std::string("action ") + kActionKeys[static_cast<std::size_t>(e.action)] + " (" + c.deedText() + ")");
        break;
      case CompanionEvent::Kind::LineStarted:
        v.target.clear();
        v.shown = 0.0f;
        v.metaText.clear();
        if (c.useLlm && c.llmOnline()) {
          v.waiting = true;
          v.waitElapsed = 0.0f;
          v.waitStage = LlmStage::Connecting;
        }
        break;
      case CompanionEvent::Kind::WaitStage:
        if (e.stage != LlmStage::Idle) v.waitStage = e.stage;
        break;
      case CompanionEvent::Kind::LineDelta:
        if (letterCount(e.text) > letterCount(v.target)) v.target = e.text;
        break;
      case CompanionEvent::Kind::LineFinished: {
        v.target = e.text;
        if (e.flag && v.waiting) {
          char meta[32];
          std::snprintf(meta, sizeof(meta), "LLM %.1f 秒", static_cast<double>(v.waitElapsed));
          v.metaText = meta;
        } else if (!e.flag) {
          v.metaText = "かんたん会話";
        }
        v.waiting = false;
        log.push_back("line " + e.text);
        break;
      }
      case CompanionEvent::Kind::Feedback: {
        const FeedbackInfo& info = e.info;
        const std::string action = kActionLabels[static_cast<std::size_t>(info.action)];
        v.reactPulse(info.player, layout.lumi + glm::vec2{0.0f, -56.0f});
        if (info.source == "chat")
          lastNote_ = std::string("ことばの調子「") + toneWord(info.player) + "（" + signedText(info.player) + "）」が、" + action + " の学びに なりました。";
        else
          lastNote_ = action + " を " + reactionWord(info.player) + "。";
        int slot = 0;
        for (int t = 0; t < kTraitCount; ++t) {
          const int points = static_cast<int>(std::lround(info.deltas[static_cast<std::size_t>(t)] * 100.0f));
          if (points == 0) continue;
          Chip chip;
          chip.text = std::string(kTraitLabels[static_cast<std::size_t>(t)]) + " " + pointsText(points);
          chip.color = kChipColors[t];
          chip.slot = slot++;
          v.chips.push_back(std::move(chip));
        }
        char text[160];
        std::snprintf(text, sizeof(text), "feedback %s player=%.2f source=%s", kActionKeys[static_cast<std::size_t>(info.action)],
                      static_cast<double>(info.player), info.source.c_str());
        log.push_back(text);
        break;
      }
      case CompanionEvent::Kind::MemoryAdded: {
        Chip chip;
        chip.text = "おぼえた: " + e.text;
        chip.color = kChipAmber;
        chip.slot = -1;
        chip.life = 3.4f;
        v.chips.push_back(std::move(chip));
        log.push_back("memory " + e.text);
        break;
      }
      case CompanionEvent::Kind::LlmStatus:
        v.statusKind = e.flag ? 1 : 2;
        v.statusText = e.flag ? "LLM つながっています（" + e.text + "）" : "かんたん会話 ― " + e.text;
        log.push_back(std::string("llm ") + (e.flag ? "online " : "offline ") + e.text);
        break;
      case CompanionEvent::Kind::StateChanged:
        refresh(true);
        break;
    }
  }
}

// Copies what the screen shows from the companion (bars, lists, which buttons work, the hint).
void CompanionRunner::refresh(bool showChange) {
  Companion& c = *companion_;
  StageView& v = *view_;
  const Persona& p = c.persona;
  for (std::size_t t = 0; t < v.traits.size(); ++t) v.traits[t].set(p.traits[t], showChange);
  const ActionProbs probs = c.actionProbs();
  for (std::size_t a = 0; a < v.probs.size(); ++a) v.probs[a].set(probs[a], false);
  v.needs[0].set(p.mood, false);
  v.needs[1].set(p.energy, false);
  v.needs[2].set(p.loneliness, false);
  v.needs[3].set(p.bond, false);
  v.highlightAction = c.phase() != Companion::Phase::Idle ? c.lastAction() : -1;
  v.mood = p.mood;
  v.energy = p.energy;
  v.turn = c.turn();
  v.canReact = c.canReact();
  v.canAct = c.canAct();
  v.canSay = c.canSay();

  switch (c.phase()) {
    case Companion::Phase::Acting: v.hint = c.name + "が うごいています…"; break;
    case Companion::Phase::AwaitReaction:
      v.hint = c.name + "が「" + kActionLabels[static_cast<std::size_t>(c.pendingAction())] + "」を しました。どう こたえる？ ボタンでも、ことばでも つたわります。";
      break;
    case Companion::Phase::Replying: v.hint = c.name + "が こたえています…"; break;
    default:
      if (c.turn() == 0) v.hint = "「ようすを見る」を おすと、" + c.name + "が じぶんで なにかを します（スペースキーでも）。";
      else if (!lastNote_.empty()) v.hint = lastNote_ + " つづけて「ようすを見る」か、はなしかける。";
      else v.hint = "「ようすを見る」で つぎの行動へ。はなしかけることも できます。";
      break;
  }

  v.memoryLines.clear();
  for (std::size_t i = c.memory.facts.size(); i > 0 && v.memoryLines.size() < static_cast<std::size_t>(StageView::kListLines); --i)
    v.memoryLines.push_back(c.memory.facts[i - 1].text);
  v.logLines.clear();
  const auto& log = c.learningLog();
  for (std::size_t i = log.size(); i > 0 && v.logLines.size() < static_cast<std::size_t>(StageView::kListLines); --i) {
    const FeedbackInfo& info = log[i - 1];
    int best = -1;
    float bestValue = 0.004f;
    for (int t = 0; t < kTraitCount; ++t) {
      if (std::abs(info.deltas[static_cast<std::size_t>(t)]) > bestValue) {
        bestValue = std::abs(info.deltas[static_cast<std::size_t>(t)]);
        best = t;
      }
    }
    LogLine line;
    line.tone = info.player > kToneDeadzone ? 1 : info.player < -kToneDeadzone ? -1 : 0;
    line.text = std::string(kActionLabels[static_cast<std::size_t>(info.action)]) + " を " + reactionWord(info.player) + "（" +
                (info.source == "chat" ? "ことば " : "ボタン ") + signedText(info.player) + "）";
    if (best >= 0)
      line.text += std::string(" → ") + kTraitLabels[static_cast<std::size_t>(best)] + " " +
                   pointsText(static_cast<int>(std::lround(info.deltas[static_cast<std::size_t>(best)] * 100.0f)));
    v.logLines.push_back(std::move(line));
  }
}

// The state as node properties, so the inspector and console tests (expect prop ...) can read it.
void CompanionRunner::writeStatus(nodes::SceneTree& tree) {
  Node* n = tree.find(node_);
  if (!n) return;
  const Companion& c = *companion_;
  setIfChanged(*n, "turn", c.turn());
  setIfChanged(*n, "phase", static_cast<int>(c.phase()));
  setIfChanged(*n, "last_action", c.lastAction());
  setIfChanged(*n, "last_line", c.lastLine());
  setIfChanged(*n, "llm_online", c.llmOnline());
  setIfChanged(*n, "feedback_count", static_cast<int>(c.learningLog().size()));
  setIfChanged(*n, "memory_count", static_cast<int>(c.memory.facts.size()));
  for (int t = 0; t < kTraitCount; ++t) setIfChanged(*n, kTraitProps[t], c.persona.traits[static_cast<std::size_t>(t)]);
}

bool CompanionRunner::command(nodes::SceneTree& tree, const std::vector<std::string>& args, std::string& out) {
  const char* usage = "使い方: companion act | praise | watch | scold | say ことば | wait [秒] | status | reset（プレイ中）";
  if (args.size() < 2) {
    out = usage;
    return false;
  }
  if (!companion_) {
    out = "育つキャラの舞台（CompanionStage2D）が動いていません。シーンに置いて play してください";
    return false;
  }
  Companion& c = *companion_;
  const std::string& sub = args[1];
  auto fail = [&](const char* why) {
    out = why;
    return false;
  };
  // Lets the companion run (in real time, not in game frames: the LLM answers in real seconds)
  // until it is no longer busy.
  StageInput quiet;
  quiet.bottomInset = view_->bottomInset;
  auto settle = [&](double seconds) {
    const auto start = std::chrono::steady_clock::now();
    while (c.busy() || (c.llm() && c.llm()->busy())) {
      if (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > seconds) return false;
      for (const std::string& line : step(tree, 1.0f / 60.0f, quiet)) std::printf("[Companion] %s\n", line.c_str());
      std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    step(tree, 1.0f / 60.0f, quiet);
    return true;
  };
  if (sub == "act") {
    if (!c.canAct()) return fail("いまは行動できません（反応待ち・返事中）");
    const int action = c.nextAction();
    out = std::string("行動: ") + kActionLabels[static_cast<std::size_t>(action)] + "（" + c.deedText() + "）";
    return true;
  }
  if (sub == "praise" || sub == "watch" || sub == "scold") {
    if (!c.canReact()) return fail("いまは反応できません（行動のあとの反応待ちのときだけ）");
    c.react(sub == "praise" ? kPraise : sub == "scold" ? kScold : kWatch);
    out = "反応: " + sub;
    return true;
  }
  if (sub == "say") {
    if (args.size() < 3) return fail("使い方: companion say ことば");
    if (!c.canSay()) return fail("いまは話しかけられません（行動中・返事中）");
    std::string text;
    for (std::size_t i = 2; i < args.size(); ++i) text += (i > 2 ? " " : "") + args[i];
    view_->input = toCodepoints(text);
    sayInput();
    out = "話しかけました: " + text;
    return true;
  }
  if (sub == "wait") {
    const double seconds = args.size() >= 3 ? std::max(std::atof(args[2].c_str()), 0.1) : 60.0;
    if (!settle(seconds)) return fail("時間切れ: まだ返事の途中です");
    out = "「" + c.lastLine() + "」";
    return true;
  }
  if (sub == "reset") {
    c.resetAll();
    refresh(false);
    out = "はじめから育て直します";
    return true;
  }
  if (sub == "status") {
    char text[512];
    std::snprintf(text, sizeof(text), "%s  %d かいめ  段階 %d  LLM %s  性格: あまえんぼ %d / こうきしん %d / まじめ %d / やんちゃ %d / おだやか %d  学び %d 回  記憶 %d",
                  c.name.c_str(), c.turn(), static_cast<int>(c.phase()), c.llmOnline() ? "つながっている" : "なし",
                  static_cast<int>(std::lround(c.persona.traits[0] * 100.0f)), static_cast<int>(std::lround(c.persona.traits[1] * 100.0f)),
                  static_cast<int>(std::lround(c.persona.traits[2] * 100.0f)), static_cast<int>(std::lround(c.persona.traits[3] * 100.0f)),
                  static_cast<int>(std::lround(c.persona.traits[4] * 100.0f)), static_cast<int>(c.learningLog().size()),
                  static_cast<int>(c.memory.facts.size()));
    out = text;
    return true;
  }
  out = usage;
  return false;
}

}  // namespace devibe::companion
