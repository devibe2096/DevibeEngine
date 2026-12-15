#include "devibe/companion/lines.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "devibe/companion/text.h"

namespace devibe::companion {

namespace {

const char* const kStyleByTrait[kTraitCount] = {
    "あまえた言い方をする（「ねえねえ」「〜してほしいな」）。",
    "なんでも知りたがる。「なんで？」「それ なあに？」とよく聞く。",
    "ていねいで しっかりした言い方をする（「〜です」「がんばります」）。",
    "いたずらっぽく笑う（「にしし」「えへへ、ばれた？」）。",
    "ゆっくり おだやかに話す（「〜だねえ」「のんびりしよう」）。",
};
const char* const kStyleNone = "まだ性格が はっきりしていない。すなおで ひかえめに話す。";

const char* const kDeeds[kActionCount][4] = {
    {"{p}の そばに ぴったり くっついた", "{p}の ひざの上に のった", "{p}の ゆびを ぎゅっと にぎった", "{p}の かたに のって ほおずりした"},
    {"光で かべに おえかきした", "ころころ ころがって 目を まわした", "つみきを たかく つんだ", "かげふみをして とびはねた"},
    {"えほんの 文字を 三つ おぼえた", "かずを 二十まで かぞえた", "ほしの ずかんを よんだ", "ひらがなを かく れんしゅうをした"},
    {"つくえの上を きれいに ふいた", "ちらかった本を ならべた", "まどの そばを そうじした", "せんたくものを たたんだ"},
    {"{p}の くつしたを ソファの下に かくした", "ものかげから わっと おどかした", "ペンを ぜんぶ さかさまに 立てた", "スリッパを 左右 ぎゃくに ならべた"},
    {"たなの うしろを たんけんした", "まどから 夜空の ほしを かぞえた", "ひきだしの おくで ふるい かぎを みつけた", "へやの すみで くもの巣を かんさつした"},
    {"クッションの上で ごろんとした", "まどべで ぼんやり 月を ながめた", "小さく まるまって うとうとした", "あかりを 小さくして ひとやすみした"},
};
const char* const kOpeners[kActionCount] = {"ねえねえ、", "みてみて、", "あのね、", "えっへん、", "にしし。", "はっけん。", "ふう。"};

const char* const kPositiveWords[] = {"ありがとう", "すごい", "えらい", "かわいい", "だいすき", "大好き", "いいこ", "いい子", "じょうず", "上手",
                                      "うれしい", "やったね", "よくできた", "がんばった", "すき", "好き", "天才", "さすが", "たすかった", "助かった"};
const char* const kNegativeWords[] = {"だめ", "ダメ", "こら", "コラ", "ばか", "バカ", "きらい", "嫌い", "やめて", "やめなさい", "うるさい",
                                      "いいかげん", "おこる", "怒", "ゆるさない", "わるいこ", "悪い子", "めっ", "いけません", "こまる", "困る"};

std::string label(int action) { return kActionLabels[static_cast<std::size_t>(action)]; }
std::string deedFor(const std::string& deed, const std::string& who) { return replaceAll(deed, "{p}", who); }

}  // namespace

std::string pickDeed(int action, Rng& rng) { return kDeeds[action][rng.below(4)]; }

std::string systemPrompt(const std::string& name, const std::string& playerName, const Persona& persona, const Memory& memory,
                         const std::string& query, int turn) {
  std::string s;
  s += "小さな灯りの精「" + name + "」になりきって、" + name + "のセリフを書く。\n";
  s += name + "は、育ててくれている人（以下「相手」。" + name + "は相手を「" + playerName + "」と呼ぶ）の部屋で暮らしている。\n\n";
  s += "# " + name + "の性格（育ち方で変わる）\n";
  for (int t = 0; t < kTraitCount; ++t)
    s += std::string("- ") + kTraitLabels[static_cast<std::size_t>(t)] + ": " + Persona::levelWord(persona.traits[static_cast<std::size_t>(t)]) + "\n";
  const int dominant = persona.dominantTrait();
  if (dominant >= 0)
    s += std::string("いちばん出ている性格は「") + kTraitLabels[static_cast<std::size_t>(dominant)] + "」。" + kStyleByTrait[dominant] + "\n";
  else
    s += std::string(kStyleNone) + "\n";
  s += "\n# " + name + "の いまの気分\n";
  s += std::string("きげん: ") + persona.moodWord() + " ／ げんき: " + persona.energyWord() + " ／ " +
       (persona.loneliness >= 0.5f ? "さみしい" : "さみしくない") + "\n";
  s += std::string("相手への なつき度: ") + persona.bondWord() + "\n";
  if (persona.bond < 0.2f) s += "まだ少し きんちょうしていて、えんりょがち。\n";
  else if (persona.bond >= 0.75f) s += "相手が大好きで、うれしさが ことばに出る。\n";
  const std::vector<std::string> recalled = memory.recall(query, turn);
  const std::string tally = memory.tallySummary();
  if (!recalled.empty() || !tally.empty()) {
    s += "\n# " + name + "が おぼえていること（「" + playerName + "」は相手のこと）\n";
    for (const std::string& fact : recalled) s += "- " + fact + "\n";
    if (!tally.empty()) s += tally + "\n";
  }
  s += "\n# セリフの決まり\n";
  s += "- " + name + "本人のことばだけを書く。相手のセリフや説明、かっこ書きは書かない。\n";
  s += "- 自分のことは「" + name + "」と言う。子どもらしい、やさしい日本語。\n";
  s += "- 1〜2 文、60 文字まで。\n";
  s += "- 絵文字・顔文字・記号は使わない。\n";
  s += "- 性格と気分を、ことばづかいに出す。";
  return s;
}

std::string actRequest(const std::string& name, int action, const std::string& deed) {
  return "【できごと】" + name + "は いま「" + label(action) + "」をした: " + deedFor(deed, "相手") + "。\n" + name +
         "が このことを 相手に話すセリフを書く。";
}

std::string reactRequest(const std::string& name, int action, const std::string& deed, float playerReward) {
  std::string what = "だまって 見守っていた", feel = "見ていてもらえて 少し安心している";
  if (playerReward > kToneDeadzone) {
    what = "ほめてくれた";
    feel = "うれしい";
  } else if (playerReward < -kToneDeadzone) {
    what = "しかった";
    feel = "しょんぼりしている";
  }
  return "【できごと】" + name + "が「" + label(action) + "」（" + deedFor(deed, "相手") + "）をしたら、相手は " + what + "。" + name +
         "は " + feel + "。\n" + name + "の ひとことを書く。";
}

std::string chatRules(const std::string& name, const std::string& playerName, int pendingAction, const std::string& deed) {
  std::string s;
  if (pendingAction >= 0) {
    s += "# いまの状況\n";
    s += name + "は ついさっき「" + label(pendingAction) + "」をした: " + deedFor(deed, "相手") +
         "。相手の次のことばは、それへの反応かもしれない。\n\n";
  }
  s += "# 返し方（JSON）\n";
  s += "- tone: 相手の いまのことばが、" + name + "に対して あたたかいか きびしいか。-1 〜 1 の数。\n";
  s += "  例: 「えらいね」「ありがとう」→ 0.8 ／ 「こら」「だめでしょ」→ -0.8 ／ 「今日は雨だね」→ 0\n";
  s += "- reply: " + name + "のセリフ。tone に合わせる（しかられたら しょんぼり、ほめられたら よろこぶ）。\n";
  s += "- remember: 相手自身のこと（好きなもの・名前・家族・ペット・しごと・予定）が ことばに出てきたら、短い一文で書く（例「" + playerName +
       "は ミケという猫を飼っている」）。" + name + "がしたことや、ほめた・しかった は書かない。なければ空文字。";
  return s;
}

std::string extractPartialReply(const std::string& json) {
  const std::size_t key = json.find("\"reply\"");
  if (key == std::string::npos) return {};
  std::size_t i = json.find(':', key + 7);
  if (i == std::string::npos) return {};
  i = json.find('"', i + 1);
  if (i == std::string::npos) return {};
  ++i;
  std::string out;
  const std::size_t n = json.size();
  while (i < n) {
    const char c = json[i];
    if (c == '"') break;
    if (c == '\\') {
      if (i + 1 >= n) break;
      const char e = json[i + 1];
      if (e == 'u') {
        if (i + 5 >= n) break;  // a \u cut in the middle: wait for the rest
        const auto cp = static_cast<char32_t>(std::strtoul(json.substr(i + 2, 4).c_str(), nullptr, 16));
        out += toUtf8(std::u32string(1, cp));
        i += 6;
        continue;
      }
      if (e == 'n') out += '\n';
      else if (e == 't') out += ' ';
      else out += e;
      i += 2;
      continue;
    }
    out += c;
    ++i;
  }
  // a multi-byte letter may be cut at the end: keep whole letters only
  return toUtf8(toCodepoints(out));
}

float guessTone(const std::string& text) {
  float score = 0.0f;
  for (const char* w : kPositiveWords)
    if (text.find(w) != std::string::npos) score += 0.7f;
  for (const char* w : kNegativeWords)
    if (text.find(w) != std::string::npos) score -= 0.7f;
  return std::clamp(score, -1.0f, 1.0f);
}

float settleTone(float llmTone, const std::string& text) {
  float tone = std::clamp(llmTone, -1.0f, 1.0f);
  if (std::abs(tone) < kToneDeadzone) tone = 0.6f * guessTone(text);
  return std::abs(tone) < kToneDeadzone ? 0.0f : tone;
}

std::string fallbackAct(const std::string& playerName, int action, const std::string& deed) {
  return std::string(kOpeners[action]) + deedFor(deed, playerName) + "よ。";
}

std::string fallbackReact(const std::string& name, float playerReward, Rng& rng) {
  static const char* const good[] = {"えへへ、ほめられた。{n}、うれしい。", "やった。{n}、もっと がんばるね。", "ほんと？ {n}、また やってみる。"};
  static const char* const bad[] = {"ごめんなさい。{n}、もう しないよ。", "しょんぼり。{n}、だめ だったんだね。", "うう、{n}、わるいこと しちゃった。"};
  static const char* const flat[] = {"{n}、みててくれたんだね。", "ふふ、{n}の こと、みてた？", "{n}、つぎは なに しようかな。"};
  const char* const* table = playerReward > kToneDeadzone ? good : playerReward < -kToneDeadzone ? bad : flat;
  return replaceAll(table[rng.below(3)], "{n}", name);
}

std::string fallbackChat(const std::string& name, float tone, Rng& rng) {
  static const char* const good[] = {"わあ、{n}、うれしいな。", "えへへ、{n}、てれちゃう。", "ありがとう。{n}、げんき でたよ。"};
  static const char* const bad[] = {"ごめんね。{n}、きを つける。", "うう、{n}、しょんぼり。", "{n}、おこらせちゃった？"};
  static const char* const flat[] = {"そうなんだ。{n}、もっと ききたいな。", "ふむふむ。{n}、おぼえておくね。", "{n}にも おしえて くれて ありがとう。"};
  const char* const* table = tone > kToneDeadzone ? good : tone < -kToneDeadzone ? bad : flat;
  return replaceAll(table[rng.below(3)], "{n}", name);
}

}  // namespace devibe::companion
