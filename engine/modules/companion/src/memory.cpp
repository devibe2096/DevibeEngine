#include "devibe/companion/memory.h"

#include <algorithm>
#include <set>

#include "devibe/companion/text.h"

namespace devibe::companion {

namespace {

std::set<std::u32string> bigrams(const std::string& text) {
  std::u32string clean;
  for (char32_t c : toCodepoints(trim(text)))
    if (c != U' ' && c != U'　') clean.push_back(c);
  std::set<std::u32string> out;
  for (std::size_t i = 0; i + 1 < clean.size(); ++i) out.insert(clean.substr(i, 2));
  if (clean.size() == 1) out.insert(clean);
  return out;
}

std::set<char32_t> keywords(const std::string& text) {
  std::set<char32_t> out;
  for (char32_t c : toCodepoints(text))
    if ((c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x30A1 && c <= 0x30FA)) out.insert(c);
  return out;
}

}  // namespace

float Memory::similarity(const std::string& a, const std::string& b) {
  const auto ga = bigrams(a), gb = bigrams(b);
  if (ga.empty() || gb.empty()) return 0.0f;
  std::size_t common = 0;
  for (const auto& g : ga) common += gb.count(g);
  return static_cast<float>(common) / static_cast<float>(ga.size() + gb.size() - common);
}

float Memory::keywordOverlap(const std::string& a, const std::string& b) {
  const auto ka = keywords(a), kb = keywords(b);
  if (ka.empty() || kb.empty()) return 0.0f;
  std::size_t common = 0;
  for (char32_t k : ka) common += kb.count(k);
  return static_cast<float>(common) / static_cast<float>(std::min(ka.size(), kb.size()));
}

bool Memory::grounded(const std::string& fact, const std::string& source) {
  if (letterCount(trim(fact)) < 2) return false;
  return keywordOverlap(fact, source) > 0.0f || similarity(fact, source) >= 0.08f;
}

bool Memory::addFact(const std::string& text, int turn) {
  const std::string clean = trim(text);
  if (letterCount(clean) < 2) return false;
  for (Fact& f : facts) {
    if (similarity(f.text, clean) >= 0.6f) {
      f.text = clean;
      f.turn = turn;
      return false;
    }
  }
  facts.push_back({clean, turn});
  while (facts.size() > kMaxFacts) facts.erase(facts.begin());
  return true;
}

std::vector<std::string> Memory::recall(const std::string& query, int turn, std::size_t count) const {
  std::vector<std::pair<float, const Fact*>> scored;
  for (const Fact& f : facts) {
    const float age = static_cast<float>(std::max(turn - f.turn, 0));
    const float nearness = std::max(similarity(f.text, query), keywordOverlap(f.text, query));
    scored.push_back({0.6f * nearness + 0.4f / (1.0f + age * 0.1f), &f});
  }
  std::stable_sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  std::vector<std::string> out;
  for (std::size_t i = 0; i < scored.size() && i < count; ++i) out.push_back(scored[i].second->text);
  return out;
}

void Memory::noteFeedback(int action, float playerReward) {
  const int kind = playerReward > kToneDeadzone ? 0 : playerReward < -kToneDeadzone ? 1 : 2;
  ++tally[static_cast<std::size_t>(action * kTallyKinds + kind)];
}

std::string Memory::tallySummary() const {
  std::string praised, scolded;
  for (int a = 0; a < kActionCount; ++a) {
    const int good = tallyCount(a, 0), bad = tallyCount(a, 1);
    if (good >= 2 && good > bad) praised += (praised.empty() ? "" : "、") + std::string(kActionLabels[static_cast<std::size_t>(a)]);
    else if (bad >= 2 && bad > good) scolded += (scolded.empty() ? "" : "、") + std::string(kActionLabels[static_cast<std::size_t>(a)]);
  }
  std::string out;
  if (!praised.empty()) out += "よく ほめられること: " + praised;
  if (!scolded.empty()) out += (out.empty() ? "" : "\n") + std::string("しかられがちなこと: ") + scolded;
  return out;
}

void Memory::addHistory(const std::string& role, const std::string& text) {
  history.push_back({role, text});
  while (history.size() > kMaxHistory) history.erase(history.begin());
}

}  // namespace devibe::companion
