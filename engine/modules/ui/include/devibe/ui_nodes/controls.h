#pragma once
// Module "ui": game UI as nodes (Godot's Control nodes), placed like Godot (anchors + offsets,
// containers) with Unreal UMG's quick "anchor presets" (pick "top right", "center", "full" ... and
// the control keeps its size and goes there).
//
//   Control                   a box with anchors / offsets (draws nothing)
//   ColorRect, Panel          a colored box / a box with a border
//   Label                     text (alignment, size, color)
//   Button, CheckBox          clickable (hover / pressed look); pressed events in play
//   TextureRect               a picture (stretch / keep aspect)
//   ProgressBar               a bar from min to max
//   VBoxContainer, HBoxContainer, GridContainer, MarginContainer, CenterContainer, PanelContainer
//                             lay out their children (size flags: fill / expand / shrink)
//
// Turn this module off with -DDEVIBE_MODULE_UI=OFF (docs/modules.md).

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/nodes/canvas_items.h"
#include "devibe/nodes/node.h"

namespace devibe::canvas {
class FontAtlas;
}

namespace devibe::ui_nodes {

void registerModule();  // safe to call more than once

// Works out every Control's rectangle (also registered as a CanvasItems layout pass).
void layoutControls(nodes::SceneTree& tree, glm::vec2 viewport, canvas::FontAtlas* font);
// The smallest size a control wants (text, children, custom_minimum_size).
glm::vec2 minimumSize(const nodes::Node& n, canvas::FontAtlas* font);

// Anchor presets (Godot's "Layout" menu / UMG's anchor picker). Keeps the control's size.
enum class Preset : int {
  Custom, TopLeft, TopRight, BottomLeft, BottomRight, CenterLeft, CenterTop, CenterRight, CenterBottom,
  Center, LeftWide, TopWide, RightWide, BottomWide, VCenterWide, HCenterWide, FullRect
};
void applyPreset(nodes::Node& control, Preset preset, glm::vec2 currentSize);
const std::vector<std::string>& presetNames();

// Mouse on the game UI in play. Returns the names of nodes that were clicked ("pressed") this frame.
struct PointerState {
  glm::vec2 position{0.0f};  // canvas units
  bool down = false, pressed = false, released = false;
};
std::vector<std::string> processPointer(nodes::SceneTree& tree, const PointerState& p);
// True when the mouse is over a control that takes clicks (the game should not take them).
bool pointerOverUi(const nodes::SceneTree& tree, glm::vec2 position);
void resetInteraction();

}  // namespace devibe::ui_nodes
