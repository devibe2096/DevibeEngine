// The left side of the lab screen (ranch, nest, champions), the status bar, the buttons, and
// BreedingLab::draw which puts the whole screen together.

#include <algorithm>
#include <cmath>

#include "devibe/nodes/transform.h"
#include "lab_views.h"

namespace devibe::breeding {

using namespace layout;
using namespace ui;

namespace views {

void drawButtons(const Ui& ui, const BreedingLab& lab) {
  for (const ButtonDef& b : buttons()) {
    const ButtonState s = buttonState(lab, b.id);
    if (!s.visible) continue;
    const bool hover = lab.hoverButton() == b.id;
    Color fill = kPanelHi, border = kLine, label = kText;
    if (s.disabled) {
      fill = kPanelLo;
      border = hex(0x222b3a);
      label = kDim;
    } else if (s.style != 0) {
      const Color base = s.style == 1 ? kColChild : kGood;
      fill = hover ? base : darken(base, 0.12f);
      border = lighten(base, hover ? 0.35f : 0.2f);
      label = hex(0x1a1410);
    } else if (s.pressed) {
      fill = kAccent;
      border = hex(0x8ea4ff);
      label = kWhite;
    } else if (hover) {
      fill = hex(0x2b3850);
      border = hex(0x46587a);
      label = kWhite;
    }
    ui.box(b.rect, fill, 9.0f, border, 1.0f);
    ui.text({b.rect.x, b.rect.y + (b.rect.h - s.fontSize * 1.32f) * 0.5f}, s.label, s.fontSize, label, true, Align::Center, b.rect.w);
  }
}

// ---------------------------------------------------------------- the ranch

namespace {

struct Palette {
  Color skyTop, skyBottom, groundTop, groundBottom, hill;
};
constexpr Palette kPalettes[kTrialCount] = {
    {hex(0x7cc4ee), hex(0xd3eefa), hex(0x86cf70), hex(0x4c9a4f), hex(0x69b866)},
    {hex(0xf5c27a), hex(0xfdeecb), hex(0x9cc75e), hex(0x5c9440), hex(0x86b552)},
    {hex(0x9fb3cf), hex(0xe4ecf6), hex(0xf3f7fc), hex(0xc3d2e4), hex(0xd5e0ee)},
    {hex(0x0d1230), hex(0x2b3063), hex(0x2c4a4c), hex(0x183032), hex(0x223c44)},
};

// Fixed "random" points for stars and snow: the same picture every run.
glm::vec2 speck(int i) {
  return {std::fmod(static_cast<float>(i) * 0.6180339f + 0.137f, 1.0f), std::fmod(static_cast<float>(i) * 0.6493f + 0.411f, 1.0f)};
}

void drawBackground(const Ui& ui, const BreedingLab& lab) {
  const int trial = lab.evo.trial;
  const Palette& pal = kPalettes[trial];
  const glm::vec2 size{kField.w, kField.h};
  const float gy = size.y * (kGroundTop - 0.10f);
  ui.vgrad({0, 0, size.x, gy + 2.0f}, pal.skyTop, pal.skyBottom, 20);
  if (trial == 3) {  // stars and a moon
    for (int i = 0; i < 46; ++i) {
      const glm::vec2 s = speck(i);
      const float tw = 0.55f + 0.45f * std::sin(lab.time * 1.7f + static_cast<float>(i) * 1.3f);
      ui.circle({s.x * size.x, s.y * gy * 0.92f}, 1.2f + 0.6f * s.x, Color{1.0f, 1.0f, 0.9f, 0.75f * tw});
    }
    ui.circle({size.x * 0.82f, gy * 0.34f}, 26.0f, hex(0xf6f1c8));
    ui.circle({size.x * 0.82f + 10.0f, gy * 0.34f - 6.0f}, 22.0f, glm::mix(pal.skyTop, pal.skyBottom, 0.3f));
  }
  for (int i = 0; i < 4; ++i) {  // far hills
    const float cx = size.x * (0.12f + 0.27f * static_cast<float>(i));
    ui.ellipse({cx, gy + 26.0f}, 190.0f + 30.0f * static_cast<float>(i % 2), 58.0f + 14.0f * static_cast<float>((i + 1) % 2), pal.hill, 28);
  }
  ui.vgrad({0, gy, size.x, size.y - gy}, pal.groundTop, pal.groundBottom, 20);
  if (trial == 0) {  // grass
    const Color g = withAlpha(pal.groundBottom, 0.55f);
    for (int i = 0; i < 22; ++i) {
      const glm::vec2 q{std::fmod(static_cast<float>(i) * 173.0f, size.x),
                        gy + 18.0f + std::fmod(static_cast<float>(i) * 97.0f, size.y - gy - 30.0f)};
      ui.poly({q, q + glm::vec2{4.0f, -11.0f}, q + glm::vec2{7.0f, 0.0f}}, g);
      ui.poly({q + glm::vec2{6.0f, 0.0f}, q + glm::vec2{12.0f, -8.0f}, q + glm::vec2{13.0f, 0.0f}}, g);
    }
  } else if (trial == 1) {  // a tall tree with fruit
    const float tx = size.x - 84.0f;
    ui.rect({tx - 9.0f, gy - 96.0f, 18.0f, 132.0f}, hex(0x7a5236));
    ui.ellipse({tx, gy - 118.0f}, 74.0f, 58.0f, hex(0x4f9a48), 28);
    ui.ellipse({tx - 34.0f, gy - 92.0f}, 46.0f, 36.0f, hex(0x5aa850), 24);
    for (int i = 0; i < 6; ++i)
      ui.circle({tx - 46.0f + static_cast<float>(i) * 18.0f, gy - 132.0f + 22.0f * std::sin(static_cast<float>(i) * 2.1f)}, 6.0f, hex(0xff6b57));
  } else if (trial == 2) {  // snow
    for (int i = 0; i < 46; ++i) {
      const glm::vec2 s = speck(i);
      const float fall = 18.0f + 26.0f * s.x;
      const float sx = std::fmod(s.x * size.x * 3.0f + std::sin(lab.time * 0.7f + static_cast<float>(i)) * 12.0f + size.x, size.x);
      const float sy = std::fmod(s.y * size.y + lab.time * fall, size.y);
      ui.circle({sx, sy}, 1.4f + 1.2f * s.y, Color{1.0f, 1.0f, 1.0f, 0.85f});
    }
  }
  if (lab.phase == BreedingLab::Phase::Trial || lab.phase == BreedingLab::Phase::Select) {  // the goal line and the lanes
    ui.rect({kGoalX, gy + 6.0f, 3.0f, size.y - gy - 12.0f}, Color{1.0f, 1.0f, 1.0f, 0.55f});
    const std::size_t n = lab.actors().size();
    for (std::size_t i = 0; i < n; ++i) {
      const float k = static_cast<float>(i) / static_cast<float>(std::max<std::size_t>(1, n - 1));
      ui.rect({60.0f, glm::mix(size.y * kRaceTop, size.y * kRaceBottom, k), kGoalX - 60.0f, 1.0f}, Color{1.0f, 1.0f, 1.0f, 0.16f});
    }
    ui.textOutlined({kGoalX - 50.0f, gy - 16.0f}, "ゴール", 12.0f, kWhite, Color{0.05f, 0.08f, 0.12f, 0.8f}, 100.0f);
  }
}

// The ring under a picked / selected creature.
void ring(const Ui& ui, glm::vec2 pos, float s, Color c) {
  std::vector<glm::vec2> pts;
  for (int i = 0; i <= 32; ++i) {
    const float a = kTau * static_cast<float>(i) / 32.0f;
    pts.push_back(pos + glm::vec2{std::cos(a) * 34.0f * s, std::sin(a) * 10.0f * s});
  }
  ui.polyline(pts, withAlpha(c, 0.28f * c.a), 7.0f, false);
  ui.polyline(pts, c, 2.5f, false);
}

}  // namespace

void drawField(Ui ui, const BreedingLab& lab) {
  ui.o = kField.pos();
  // keep hills, snow and creatures inside the panel
  const render::Rect before = ui.p.clip();
  const glm::mat3 m = ui.p.view() * ui.xf;
  const glm::vec2 a = nodes::apply2D(m, kField.pos()), b = nodes::apply2D(m, {kField.right(), kField.bottom()});
  const float x0 = std::max(before.x, std::min(a.x, b.x)), y0 = std::max(before.y, std::min(a.y, b.y));
  const float x1 = std::min(before.x + before.w, std::max(a.x, b.x)), y1 = std::min(before.y + before.h, std::max(a.y, b.y));
  if (x1 <= x0 || y1 <= y0) return;
  ui.p.setClip({x0, y0, x1 - x0, y1 - y0});

  drawBackground(ui, lab);
  std::vector<const BreedingLab::Actor*> order;
  for (const BreedingLab::Actor& actor : lab.actors()) order.push_back(&actor);
  std::stable_sort(order.begin(), order.end(), [](const auto* x, const auto* y) { return x->pos.y < y->pos.y; });
  const bool busy = lab.busy();
  using Phase = BreedingLab::Phase;
  for (const BreedingLab::Actor* actor : order) {
    const Creature* c = lab.evo.get(actor->id);
    if (!c) continue;
    const float s = depthScale(actor->pos.y) * actor->shrink;
    float alpha = std::clamp((lab.time - actor->born) / 0.5f, 0.0f, 1.0f);
    const bool chosen = c->rank >= 0 && c->selected;
    if ((lab.phase == Phase::Select || lab.phase == Phase::Breed) && !chosen) alpha *= 0.38f;
    if (actor->id == lab.pairA) ring(ui, actor->pos, s, kColA);
    else if (actor->id == lab.pairB) ring(ui, actor->pos, s, kColB);
    else if (busy && chosen && lab.phase != Phase::Trial) ring(ui, actor->pos, s, kGood);
    else if (actor->id == lab.hoverCreature() && !busy) ring(ui, actor->pos, s, Color{1.0f, 1.0f, 1.0f, 0.55f});
    const float hop = lab.phase == Phase::Breed && chosen ? 1.0f : 0.0f;
    ui.creature(*c, actor->pos, s * kFieldCreatureScale, lab.time, std::max(actor->moving, hop), actor->facing, alpha);
    const float h = creatureHeight(c->genes) * s * kFieldCreatureScale;
    ui.textOutlined({actor->pos.x - 60.0f, actor->pos.y + 5.0f}, c->name, 11.0f, withAlpha(kWhite, alpha),
                    Color{0.05f, 0.08f, 0.12f, 0.85f * alpha}, 120.0f);
    const glm::vec2 tagAt{actor->pos.x, actor->pos.y - h - 20.0f};
    if (actor->id == lab.pairA) {
      ui.pill(tagAt, "親A", kColA);
    } else if (actor->id == lab.pairB) {
      ui.pill(tagAt, "親B", kColB);
    } else if (busy && c->rank >= 0 && (lab.phase != Phase::Trial || lab.phaseProgress > 0.85f)) {
      ui.pill(tagAt, fmt("%d位 %.1f", c->rank + 1, c->score), chosen ? kGood : hex(0x8494ab));
    }
  }
  const int trial = lab.evo.trial;
  ui.box({12, 12, 150, 28}, Color{0.05f, 0.08f, 0.12f, 0.62f}, 14.0f);
  ui.circle({28, 26}, 5.0f, kTrialColors[trial]);
  ui.text({40, 17}, trialLabel(trial), 13.0f, kWhite, true);
  ui.box({kField.w - 204.0f, 12.0f, 192.0f, 28.0f}, Color{0.05f, 0.08f, 0.12f, 0.45f}, 14.0f);
  ui.text({kField.w - 204.0f, 17.0f}, "クリックで親A・親Bをえらぶ", 12.0f, Color{1.0f, 1.0f, 1.0f, 0.9f}, false, Align::Center, 192.0f);
  ui.p.setClip(before);
}

// ---------------------------------------------------------------- the nest

void drawNest(Ui ui, const BreedingLab& lab) {
  ui.o = kNest.pos();
  const Evolution& evo = lab.evo;
  ui.text({0, 0}, "次の世代の巣", 13.0f, kText, true);
  ui.text({96, 1}, fmt("%d / %d", lab.nestShown, evo.populationSize), 12.0f, lab.nestShown > 0 ? kColChild : kSub, true);
  ui.text({150, 1}, "空きは「次の世代へ」で、えらばれた個体の子が入ります", 11.0f, kDim);
  for (int i = 0; i < evo.populationSize; ++i) {
    const Rect r{static_cast<float>(i) * (kNestSlot.x + kNestGap), kNestTop, kNestSlot.x, kNestSlot.y};
    if (i < lab.nestShown && i < static_cast<int>(evo.nest.size())) {
      const Creature* c = evo.get(evo.nest[static_cast<std::size_t>(i)]);
      const bool mine = c->byPlayer, isFocus = c->id == lab.focus;
      ui.box(r, i == lab.hoverNest() ? lighten(kPanelHi, 0.08f) : kPanelHi, 8.0f, mine ? kColChild : (isFocus ? kText : kLine),
             mine || isFocus ? 2.0f : 1.0f);
      float pop = 1.0f;  // a newborn pops a little
      if (c->id == lab.cmpChild) pop = 1.0f + 0.35f * std::sin(std::clamp((lab.time - lab.lastBornTime) / 0.45f, 0.0f, 1.0f) * kTau * 0.5f);
      const Rect inner = r.grow(-4.0f);
      ui.portrait(c, {inner.center().x - inner.w * pop * 0.5f, inner.center().y - inner.h * pop * 0.5f, inner.w * pop, inner.h * pop}, lab.time);
    } else {
      ui.box(r, kPanelLo, 8.0f, withAlpha(kLine, 0.8f), 1.0f);
      std::vector<glm::vec2> circle;
      for (int k = 0; k <= 20; ++k) {
        const float a = kTau * static_cast<float>(k) / 20.0f;
        circle.push_back(r.center() + glm::vec2{0.0f, 3.0f} + glm::vec2{std::cos(a), std::sin(a)} * 9.0f);
      }
      ui.polyline(circle, withAlpha(kDim, 0.5f), 1.5f, false);
    }
  }
}

// ---------------------------------------------------------------- the champions

void drawGallery(Ui ui, const BreedingLab& lab) {
  ui.o = kGallery.pos();
  ui.text({0, 0}, "歴代チャンピオン", 13.0f, kText, true);
  const auto& h = lab.evo.history;
  if (h.empty()) {
    ui.text({0, 44}, "「次の世代へ」で試練をすると、世代ごとの 1 位がここに並び、体の変化を見くらべられます", 12.0f, kDim);
    return;
  }
  ui.text({124, 1}, "世代ごとの 1 位（古い順）。体と動きの変化を見くらべる", 11.0f, kDim);
  const int from = std::max(0, static_cast<int>(h.size()) - kGalleryMax);
  const int shown = static_cast<int>(h.size()) - from;
  for (int i = 0; i < shown; ++i) {
    const HistoryEntry& e = h[static_cast<std::size_t>(from + i)];
    const Creature* c = lab.evo.get(e.champion);
    const Rect r{static_cast<float>(i) * (kGallerySlotW + 4.0f), kGalleryTop, kGallerySlotW, kGallery.h - kGalleryTop};
    const bool newest = i == shown - 1, isFocus = c && c->id == lab.focus;
    ui.box(r, newest || i == lab.hoverGallery() ? kPanelHi : kPanelLo, 8.0f, newest ? kColChild : (isFocus ? kText : kLine),
           newest ? 2.0f : 1.0f);
    ui.portrait(c, {r.x + 6.0f, r.y + 4.0f, kGallerySlotW - 12.0f, r.h - 34.0f}, lab.time, newest ? 1.0f : 0.0f);
    ui.circle({r.x + 10.0f, r.bottom() - 19.0f}, 3.0f, kTrialColors[std::clamp(e.trial, 0, kTrialCount - 1)]);
    ui.text({r.x + 16.0f, r.bottom() - 27.0f}, fmt("第%d世代", e.generation), 11.0f, kText, true);
    ui.text({r.x, r.bottom() - 14.0f}, fmt("%.1f 点", e.best), 10.0f, newest ? kColChild : kSub, false, Align::Center, kGallerySlotW);
  }
}

// ---------------------------------------------------------------- the status bar

void drawStatus(Ui ui, const BreedingLab& lab) {
  ui.o = kStatus.pos();
  const bool busy = lab.busy();
  const float cy = kStatus.h * 0.5f;
  for (int i = 0; i < 8; ++i) {  // the moving mark: dots going round while waiting
    const float a = kTau * static_cast<float>(i) / 8.0f;
    const glm::vec2 at{16.0f + std::cos(a) * 7.0f, cy + std::sin(a) * 7.0f};
    if (busy) {
      const float head = std::fmod(lab.time * 9.0f, 8.0f);
      const float d = std::fmod(head - static_cast<float>(i) + 8.0f, 8.0f);
      ui.circle(at, 2.0f, withAlpha(kGood, 1.0f - d / 8.0f));
    } else {
      ui.circle(at, 1.4f, withAlpha(kDim, 0.6f));
    }
  }
  ui.text({34.0f, cy - 9.0f}, lab.statusText(), 12.0f, busy ? kText : kSub);
  if (!busy && !lab.autoEvolve) return;
  float x = kStatus.w - 372.0f;
  for (int ph = 1; ph <= 4; ++ph) {  // the four steps
    const float w = 52.0f;
    const Rect r{x, cy - 10.0f, w, 20.0f};
    const bool done = busy && ph < static_cast<int>(lab.phase), current = busy && ph == static_cast<int>(lab.phase);
    ui.box(r, kPanelLo, 10.0f, current ? kGood : kLine, 1.0f);
    if (current) ui.box({r.x + 1.0f, r.y + 1.0f, std::max(18.0f, (w - 2.0f) * lab.phaseProgress), 18.0f}, glm::mix(kPanelLo, kGood, 0.35f), 9.0f);
    else if (done) ui.box(r.grow(-1.0f), glm::mix(kPanelLo, kGood, 0.18f), 9.0f);
    ui.text({x, cy - 8.0f}, BreedingLab::phaseLabel(static_cast<BreedingLab::Phase>(ph)), 11.0f, current || done ? kText : kDim, current,
            Align::Center, w);
    x += w + 6.0f;
  }
  const int sec = static_cast<int>(lab.busyElapsed);
  ui.text({x + 4.0f, cy - 9.0f}, fmt("%s経過 %d:%02d", lab.autoEvolve ? "自動  " : "", sec / 60, sec % 60), 12.0f, kText, true, Align::Right,
          kStatus.w - x - 16.0f);
}

}  // namespace views

void BreedingLab::draw(nodes::CanvasPainter& painter, const glm::mat3& xf) const {
  const Ui ui{painter, xf};
  // background: in play wider than the screen (a wide window shows more to the sides);
  // in the editor's 2D view only the screen itself, so the grid around it stays visible
  const float side = painter.editorView ? 0.0f : 2000.0f;
  if (!painter.editorView) ui.rect({-side, -1200.0f, kScreen.x + side * 2.0f, 3120.0f}, kBg);
  ui.vgrad({-side, 0.0f, kScreen.x + side * 2.0f, kScreen.y}, kBgTop, kBg, 36);
  ui.rect({-side, 55.0f, kScreen.x + side * 2.0f, 1.0f}, withAlpha(kLine, 0.7f));
  ui.text({20, 12}, "ブリードラボ", 24.0f, kText, true);
  ui.text({196, 17}, fmt("第 %d 世代", evo.generation), 17.0f, kColChild, true);
  ui.text({596, 21}, "試練", 13.0f, kSub, false, Align::Right, 64.0f);
  for (const Rect& r : {kFieldPanel, kNestPanel, kGalleryPanel, kSidePanel, kStatusPanel}) ui.box(r, kPanel, 12.0f, kLine, 1.0f);
  views::drawField(ui, *this);
  views::drawNest(ui, *this);
  views::drawGallery(ui, *this);
  if (tab == Tab::Pair) views::drawCompare(ui, *this);
  else if (tab == Tab::Tree) views::drawTree(ui, *this);
  else views::drawHistory(ui, *this);
  views::drawStatus(ui, *this);
  views::drawButtons(ui, *this);
}

}  // namespace devibe::breeding
