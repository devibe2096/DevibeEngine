#pragma once
// Private to the breeding module: where things are on the lab screen (1280 x 720), shared by the
// drawing (lab_views.cpp) and the pointer handling (breeding_lab.cpp). The numbers are the same as
// in the Godot version's scene (BreedLab, lab/breed_lab.tscn).

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/breeding/breeding_lab.h"

namespace devibe::breeding::layout {

struct Rect {
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
  constexpr bool has(glm::vec2 p) const { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
  constexpr glm::vec2 pos() const { return {x, y}; }
  constexpr glm::vec2 center() const { return {x + w * 0.5f, y + h * 0.5f}; }
  constexpr float right() const { return x + w; }
  constexpr float bottom() const { return y + h; }
  constexpr Rect grow(float d) const { return {x - d, y - d, w + d * 2.0f, h + d * 2.0f}; }
};

inline constexpr glm::vec2 kScreen{1280.0f, 720.0f};
// panels (the rounded backgrounds)
inline constexpr Rect kFieldPanel{16, 68, 800, 392};
inline constexpr Rect kNestPanel{16, 468, 800, 84};
inline constexpr Rect kGalleryPanel{16, 560, 800, 116};
inline constexpr Rect kSidePanel{828, 68, 436, 608};
inline constexpr Rect kStatusPanel{16, 684, 1248, 28};
// views (what is drawn inside; each view draws in its own space, 0, 0 = its top left)
inline constexpr Rect kField{18, 70, 796, 388};
inline constexpr Rect kNest{28, 474, 540, 76};
inline constexpr Rect kGallery{28, 566, 776, 104};
inline constexpr Rect kPage{840, 122, 412, 542};
inline constexpr Rect kStatus{16, 684, 1248, 28};

// the ranch
inline constexpr float kGroundTop = 0.56f, kGroundBottom = 0.93f;
inline constexpr float kRaceTop = 0.50f, kRaceBottom = 0.92f;  // the 12 lanes of a trial
inline constexpr float kRaceScale = 0.60f;                      // creatures are smaller while racing
inline constexpr float kFieldCreatureScale = 1.08f;
inline constexpr float kGoalX = kField.w - 150.0f;
float depthScale(float y);  // smaller further back

// the nest
inline constexpr glm::vec2 kNestSlot{40.0f, 50.0f};
inline constexpr float kNestGap = 5.0f, kNestTop = 24.0f;
int nestSlotAt(glm::vec2 local, int slots);
// the champions
inline constexpr float kGallerySlotW = 82.0f, kGalleryTop = 22.0f;
inline constexpr int kGalleryMax = 9;
int gallerySlotAt(glm::vec2 local);

// buttons
struct ButtonDef {
  const char* id;
  Rect rect;
};
const std::vector<ButtonDef>& buttons();
struct ButtonState {
  bool visible = true, disabled = false, pressed = false;
  int style = 0;  // 0 normal, 1 "breed" (gold), 2 "next generation" (green)
  float fontSize = 14.0f;
  std::string label;
};
ButtonState buttonState(const BreedingLab& lab, const std::string& id);

// the family tree: cards in the page's space
struct TreeNode {
  Rect rect;
  int id = 0;    // 0 = nobody (a founder has no parents)
  int kind = 0;  // 0 grandparent, 1 parent A, 2 parent B, 3 the center, 4 child
};
std::vector<TreeNode> treeLayout(const BreedingLab& lab);
inline constexpr float kTreeKidsY = 456.0f;
inline constexpr int kTreeKidsShown = 8;

}  // namespace devibe::breeding::layout
