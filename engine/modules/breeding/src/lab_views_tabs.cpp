// The right side of the lab screen: the three tabs (pair / family tree / evolution).

#include <algorithm>
#include <cmath>

#include "lab_views.h"

namespace devibe::breeding::views {

using namespace layout;
using namespace ui;

// ---------------------------------------------------------------- pair: parent A, parent B and the child, gene by gene

namespace {

void drawCard(const Ui& ui, const BreedingLab& lab, Rect r, const Creature* c, const char* role, Color color, const char* hint) {
  if (!c) {
    ui.box(r, kPanelLo, 10.0f, glm::mix(kPanelLo, color, 0.35f), 1.0f);
    ui.text({r.x + 10.0f, r.y + 8.0f}, role, 12.0f, withAlpha(color, 0.7f), true);
    ui.text({r.x, r.y + 70.0f}, hint, 11.0f, kDim, false, Align::Center, r.w);
    return;
  }
  ui.box(r, kPanelHi, 10.0f, color, 2.0f);
  const float tw = ui.textWidth(role, 11.0f) + 14.0f;
  ui.box({r.x + 8.0f, r.y + 8.0f, tw, 18.0f}, color, 9.0f);
  ui.text({r.x + 8.0f, r.y + 10.0f}, role, 11.0f, kInk, true, Align::Center, tw);
  ui.text({r.x, r.y + 10.0f}, fmt("第%d世代", c->generation), 10.0f, kSub, false, Align::Right, r.w - 10.0f);
  float pop = 1.0f;  // the newborn pops a little
  if (c->id == lab.cmpChild) pop = 1.0f + 0.18f * std::sin(std::clamp((lab.time - lab.lastBornTime) / 0.5f, 0.0f, 1.0f) * kTau * 0.5f);
  const Rect pr{r.x + 8.0f, r.y + 28.0f, r.w - 16.0f, 72.0f};
  ui.portrait(c, {pr.center().x - pr.w * pop * 0.5f, pr.center().y - pr.h * pop * 0.5f, pr.w * pop, pr.h * pop}, lab.time);
  ui.text({r.x, r.y + 103.0f}, c->name, 15.0f, kText, true, Align::Center, r.w);
  ui.text({r.x + 4.0f, r.y + 124.0f}, personality(c->genes), 11.0f, kSub, false, Align::Center, r.w - 8.0f);
  if (c->parentA == 0) ui.text({r.x, r.y + 140.0f}, "はじまりの世代", 10.0f, kDim, false, Align::Center, r.w);
  else if (c->mutationCount() > 0) ui.text({r.x, r.y + 140.0f}, fmt("突然変異 %d か所", c->mutationCount()), 10.0f, kMut, false, Align::Center, r.w);
  else ui.text({r.x, r.y + 140.0f}, "突然変異なし", 10.0f, kDim, false, Align::Center, r.w);
}

}  // namespace

void drawCompare(Ui ui, const BreedingLab& lab) {
  ui.o = kPage.pos();
  const Evolution& evo = lab.evo;
  const Creature* trio[3] = {evo.get(lab.cmpA), evo.get(lab.cmpB), evo.get(lab.cmpChild)};
  const char* const roles[3] = {"親A", "親B", "子"};
  const Color colors[3] = {kColA, kColB, kColChild};
  const char* const hints[3] = {"牧場でえらぶ", "牧場でえらぶ", "「子を産む」で誕生"};
  const float barX[3] = {96.0f, 184.0f, 272.0f}, barW[3] = {80.0f, 80.0f, 72.0f};
  const float tagX = 350.0f, statTop = 188.0f, statH = 17.0f, geneTop = 264.0f, geneH = 13.75f, viewH = 496.0f;
  for (int i = 0; i < 3; ++i)
    drawCard(ui, lab, {static_cast<float>(i) * 140.0f, 0.0f, 132.0f, 158.0f}, trio[i], roles[i], colors[i], hints[i]);

  const float headY = 168.0f;
  ui.text({0, headY}, "能力と遺伝子", 11.0f, kSub, true);
  for (int i = 0; i < 3; ++i) ui.text({barX[i], headY}, roles[i], 11.0f, colors[i], true, Align::Center, barW[i]);
  ui.text({tagX, headY}, "どこから", 10.0f, kDim, false, Align::Center, 62.0f);

  for (int s = 0; s < kStatCount; ++s) {  // abilities (they come from the genes)
    const float y = statTop + static_cast<float>(s) * statH;
    const bool isTrial = s == evo.trial;
    ui.text({8, y}, statLabel(s), 12.0f, isTrial ? kText : kSub, true);
    if (isTrial) ui.circle({2.5f, y + 8.0f}, 2.5f, kTrialColors[evo.trial]);
    for (int i = 0; i < 3; ++i) {
      const Rect r{barX[i], y + 3.0f, barW[i], 10.0f};
      if (!trio[i]) {
        ui.box(r, kPanelLo, 5.0f);
        continue;
      }
      const float v = static_cast<float>(trio[i]->stat(s));
      ui.bar(r, v / 100.0f, colors[i]);
      ui.text({r.x, y + 1.0f}, fmt("%d", static_cast<int>(std::lround(v))), 10.0f, Color{1.0f, 1.0f, 1.0f, 0.92f}, true, Align::Right, r.w - 4.0f);
    }
  }
  ui.rect({0, geneTop - 5.0f, kPage.w, 1.0f}, withAlpha(kLine, 0.8f));

  const Creature* child = trio[2];
  for (int g = 0; g < kGeneCount; ++g) {  // the 16 genes
    const float y = geneTop + static_cast<float>(g) * geneH;
    ui.rect({0, y + 3.0f, 3.0f, geneH - 5.0f}, kGroupColors[geneGroup(g)]);
    ui.text({8, y - 1.0f}, geneLabel(g), 11.0f, kText);
    for (int i = 0; i < 3; ++i) {
      const Rect r{barX[i], y + 3.0f, barW[i], 7.0f};
      if (!trio[i]) {
        ui.box(r, kPanelLo, 3.0f);
        continue;
      }
      // the hue gene is shown in its own color
      ui.bar(r, gf(*trio[i], g), g == kHue ? bodyColor(trio[i]->genes) : colors[i]);
    }
    if (!child) continue;
    // on the child's bar: where the parents' values are
    if (trio[0]) ui.rect({barX[2] + barW[2] * gf(*trio[0], g) - 1.0f, y + 1.0f, 2.0f, 11.0f}, kColA);
    if (trio[1]) ui.rect({barX[2] + barW[2] * gf(*trio[1], g) - 1.0f, y + 1.0f, 2.0f, 11.0f}, kColB);
    // which parent it came from, and whether it mutated
    const Origin from = child->origin[static_cast<std::size_t>(g)];
    ui.text({tagX, y - 1.0f}, from == Origin::B ? "B" : (from == Origin::Blend ? "A+B" : "A"), 11.0f,
            from == Origin::B ? kColB : (from == Origin::Blend ? kText : kColA), true);
    const Mutation mut = child->mutation[static_cast<std::size_t>(g)];
    if (mut != Mutation::None)
      ui.text({tagX + 26.0f, y - 1.0f}, mut == Mutation::Big ? "大変異" : "変異", mut == Mutation::Big ? 10.0f : 11.0f, kMut, true);
  }
  float lx = 0.0f;
  for (int k = 0; k < kGroupCount; ++k) {  // what the colors at the left mean
    ui.rect({lx, viewH - 11.0f, 3.0f, 9.0f}, kGroupColors[k]);
    ui.text({lx + 7.0f, viewH - 14.0f}, groupLabel(k), 10.0f, kDim);
    lx += 54.0f;
  }
  ui.text({226.0f, viewH - 14.0f}, "子の棒の印 = 親A・親Bの値", 10.0f, kDim, false, Align::Right, kPage.w - 226.0f);
}

// ---------------------------------------------------------------- family tree: up to the grandparents, children below

namespace {

// From the bottom of the upper card to the top of the lower card (down, across, down).
void elbow(const Ui& ui, glm::vec2 from, glm::vec2 to, Color c) {
  const float mid = (from.y + to.y) * 0.5f;
  ui.polyline({from, {from.x, mid}, {to.x, mid}, to}, c, 2.0f);
}

}  // namespace

void drawTree(Ui ui, const BreedingLab& lab) {
  ui.o = kPage.pos();
  const Evolution& evo = lab.evo;
  const Creature* me = evo.get(lab.focus);
  if (!me) {
    ui.text({0, 200}, "牧場・巣・チャンピオンから 1 体えらぶと、家系図が出ます", 12.0f, kDim, false, Align::Center, kPage.w);
    return;
  }
  ui.text({0, 0}, me->name + " の家系", 16.0f, kText, true);
  ui.text({0, 3}, "クリックでたどる", 11.0f, kDim, false, Align::Right, kPage.w);
  const std::vector<TreeNode> nodes = treeLayout(lab);  // 0-3 grandparents, 4-5 parents, 6 the center, then the children

  const Color lineCol = lighten(kLine, 0.25f), faint = glm::mix(kPanel, lineCol, 0.35f);
  const Rect& self = nodes[6].rect;
  for (int par = 0; par < 2; ++par) {  // the lines first, so the cards lie on top
    const TreeNode& parent = nodes[static_cast<std::size_t>(4 + par)];
    const float px = parent.rect.center().x;
    elbow(ui, {px, parent.rect.bottom()}, {self.center().x + (par == 0 ? -30.0f : 30.0f), self.y}, parent.id != 0 ? lineCol : faint);
    for (int q = 0; q < 2; ++q) {
      const TreeNode& gp = nodes[static_cast<std::size_t>(par * 2 + q)];
      elbow(ui, {gp.rect.center().x, gp.rect.bottom()}, {px + (q == 0 ? -22.0f : 22.0f), parent.rect.y}, gp.id != 0 ? lineCol : faint);
    }
  }
  for (std::size_t i = 0; i < 7; ++i) {
    const TreeNode& n = nodes[i];
    const Rect& r = n.rect;
    const Creature* c = evo.get(n.id);
    if (!c) {
      ui.box(r, kPanelLo, 10.0f, withAlpha(kLine, 0.6f), 1.0f);
      ui.text({r.x, r.center().y - 8.0f}, "はじまりの世代", 10.0f, kDim, false, Align::Center, r.w);
      continue;
    }
    const bool isFocus = c->id == lab.focus, isParent = n.kind == 1 || n.kind == 2;
    const Color color = n.kind == 1 ? kColA : (n.kind == 2 ? kColB : (n.kind == 3 ? kColChild : lighten(kLine, 0.3f)));
    const float nameSize = n.kind == 3 ? 17.0f : (isParent ? 14.0f : 12.0f);
    ui.box(r, c->id == lab.hoverTree() && !isFocus ? lighten(kPanelHi, 0.06f) : kPanelHi, 10.0f, color, isFocus || isParent ? 2.0f : 1.0f);
    const float textH = nameSize + 20.0f;
    ui.portrait(c, {r.x + 6.0f, r.y + 6.0f, r.w - 12.0f, r.h - textH - 10.0f}, lab.time, isFocus ? 1.0f : 0.0f);
    ui.text({r.x, r.bottom() - textH - 2.0f}, c->name, nameSize, kText, true, Align::Center, r.w);
    std::string sub = fmt("第%d世代", c->generation);
    if (isFocus) sub += " ・ " + personality(c->genes);
    ui.text({r.x + 2.0f, r.bottom() - 17.0f}, sub, 10.0f, kSub, false, Align::Center, r.w - 4.0f);
    if (isParent) {
      const char* role = n.kind == 1 ? "親A" : "親B";
      const float tw = ui.textWidth(role, 10.0f) + 12.0f;
      ui.box({r.x + 6.0f, r.y + 6.0f, tw, 16.0f}, color, 8.0f);
      ui.text({r.x + 6.0f, r.y + 7.0f}, role, 10.0f, kInk, true, Align::Center, tw);
    }
  }
  const std::vector<int> kids = evo.childrenOf(me->id);
  ui.text({0, kTreeKidsY + 10.0f}, fmt("子ども %d", static_cast<int>(kids.size())), 12.0f, kSub, true);
  if (kids.empty()) ui.text({70, kTreeKidsY + 11.0f}, "まだいません", 11.0f, kDim);
  for (std::size_t i = 7; i < nodes.size(); ++i) {
    const Creature* kc = evo.get(nodes[i].id);
    ui.box(nodes[i].rect, nodes[i].id == lab.hoverTree() ? kPanelHi : kPanelLo, 7.0f, kc && kc->byPlayer ? kColChild : kLine, 1.0f);
    ui.portrait(kc, nodes[i].rect.grow(-3.0f), lab.time);
  }
  if (static_cast<int>(kids.size()) > kTreeKidsShown)
    ui.text({70.0f + static_cast<float>(kTreeKidsShown) * 40.0f + 4.0f, kTreeKidsY + 11.0f},
            fmt("ほか %d", static_cast<int>(kids.size()) - kTreeKidsShown), 11.0f, kDim);
}

// ---------------------------------------------------------------- evolution: the score chart and how far each gene moved

void drawHistory(Ui ui, const BreedingLab& lab) {
  ui.o = kPage.pos();
  const Evolution& evo = lab.evo;
  const auto& h = evo.history;
  const Rect chart{30.0f, 26.0f, 378.0f, 156.0f};
  ui.text({0, 0}, "試練の点のうつりかわり", 13.0f, kText, true);
  ui.rect({kPage.w - 124.0f, 9.0f, 14.0f, 3.0f}, kColChild);
  ui.text({kPage.w - 105.0f, 2.0f}, "最高", 11.0f, kSub);
  ui.rect({kPage.w - 62.0f, 9.0f, 14.0f, 3.0f}, kColB);
  ui.text({kPage.w - 43.0f, 2.0f}, "平均", 11.0f, kSub);
  ui.box(chart.grow(4.0f), kPanelLo, 8.0f);

  float lo = 0.0f, hi = 100.0f;  // the range follows the data, in steps of 10
  if (!h.empty()) {
    lo = 100.0f;
    hi = 0.0f;
    for (const HistoryEntry& e : h) {
      lo = std::min(lo, static_cast<float>(e.avg));
      hi = std::max(hi, static_cast<float>(e.best));
    }
    lo = std::floor((lo - 4.0f) / 10.0f) * 10.0f;
    hi = std::ceil((hi + 2.0f) / 10.0f) * 10.0f;
    if (hi - lo < 20.0f) hi = lo + 20.0f;
  }
  const int steps = static_cast<int>(std::lround((hi - lo) / 10.0f));
  for (int i = 0; i <= steps; ++i) {
    const float v = lo + 10.0f * static_cast<float>(i);
    const float y = chart.bottom() - chart.h * (v - lo) / (hi - lo);
    ui.rect({chart.x, y, chart.w, 1.0f}, withAlpha(kLine, 0.55f));
    if (steps <= 6 || i % 2 == 0) ui.text({0, y - 7.0f}, fmt("%d", static_cast<int>(v)), 10.0f, kDim, false, Align::Right, chart.x - 8.0f);
  }
  if (h.empty()) {
    ui.text({chart.x, chart.center().y - 8.0f}, "まだ記録がありません（「次の世代へ」で試練をすると増えます）", 11.0f, kDim, false, Align::Center,
            chart.w);
  } else {
    const std::size_t n = h.size();
    std::vector<glm::vec2> best, avg;
    const float segW = chart.w / static_cast<float>(n);
    for (std::size_t i = 0; i < n; ++i) {
      const float x = chart.x + (n > 1 ? chart.w * static_cast<float>(i) / static_cast<float>(n - 1) : chart.w * 0.5f);
      best.push_back({x, chart.bottom() - chart.h * (static_cast<float>(h[i].best) - lo) / (hi - lo)});
      avg.push_back({x, chart.bottom() - chart.h * (static_cast<float>(h[i].avg) - lo) / (hi - lo)});
      // along the bottom: the color of that generation's trial
      ui.rect({chart.x + segW * static_cast<float>(i), chart.bottom() + 1.0f, segW + 0.5f, 3.0f},
              kTrialColors[std::clamp(h[i].trial, 0, kTrialCount - 1)]);
    }
    if (n > 1) {
      for (std::size_t i = 0; i + 1 < n; ++i)  // a faint fill between best and average, one piece per step
        ui.poly({best[i], best[i + 1], avg[i + 1], avg[i]}, withAlpha(kColChild, 0.07f));
      ui.polyline(avg, kColB, 2.0f);
      ui.polyline(best, kColChild, 2.5f);
    }
    if (n <= 24)
      for (std::size_t i = 0; i < n; ++i) {
        ui.circle(avg[i], 2.5f, kColB);
        ui.circle(best[i], 3.0f, kColChild);
      }
    ui.text({chart.x, chart.bottom() + 8.0f}, fmt("第%d世代", h.front().generation), 10.0f, kDim);
    ui.text({chart.x, chart.bottom() + 8.0f}, fmt("第%d世代", h.back().generation), 10.0f, kDim, false, Align::Right, chart.w);
    const double gain = h.back().avg - h.front().avg;
    ui.text({chart.x, chart.bottom() + 8.0f}, fmt("平均 %.1f（はじめから %+.1f）", h.back().avg, gain), 11.0f, gain > 0.5 ? kGood : kSub, true,
            Align::Center, chart.w);
  }

  const float geneTop = 236.0f, geneH = 18.5f, trackX = 96.0f, trackW = 254.0f;
  ui.text({0, geneTop - 26.0f}, "遺伝子の平均", 13.0f, kText, true);
  ui.text({96, geneTop - 24.0f}, fmt("白い印 = 第 1 世代。棒 = 今（第 %d 世代）", evo.generation), 11.0f, kDim);
  const Genes now = evo.geneAverage(evo.population);
  for (int g = 0; g < kGeneCount; ++g) {
    const float y = geneTop + static_cast<float>(g) * geneH;
    const Color col = kGroupColors[geneGroup(g)];
    const float value = static_cast<float>(now[static_cast<std::size_t>(g)]);
    const float first = static_cast<float>(lab.firstAvg[static_cast<std::size_t>(g)]);
    ui.rect({0, y + 4.0f, 3.0f, geneH - 8.0f}, col);
    ui.text({8, y + 1.0f}, geneLabel(g), 12.0f, kText);
    ui.bar({trackX, y + 5.0f, trackW, 9.0f}, value, col);
    ui.rect({trackX + trackW * first - 1.0f, y + 2.0f, 2.0f, 15.0f}, Color{1.0f, 1.0f, 1.0f, 0.85f});
    const float d = value - first;
    ui.text({trackX + trackW + 6.0f, y + 1.0f}, fmt("%+.2f", d), 11.0f, std::fabs(d) < 0.05f ? kDim : (d > 0.0f ? kGood : kColA), true,
            Align::Right, kPage.w - trackX - trackW - 6.0f);
  }
}

}  // namespace devibe::breeding::views
