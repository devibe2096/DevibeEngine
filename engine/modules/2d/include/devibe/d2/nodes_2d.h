#pragma once
// Module "2d": 2D node classes (Godot-like), drawn by nodes::CanvasItems.
//
//   Sprite2D   a picture (or a colored rectangle when there is no picture)
//   Polygon2D  a regular polygon / circle (sides, radius)
//   Marker2D   a point to remember (a cross, only in the editor)
//   Camera2D   in play, the 2D world is seen from here (zoom); UI controls do not move with it
//
// Turn this module off with -DDEVIBE_MODULE_2D=OFF (docs/modules.md).

#include <glm/glm.hpp>

#include "devibe/nodes/node.h"

namespace devibe::d2 {

void registerModule();  // safe to call more than once

// The 2D camera in play: the current Camera2D (first enabled one), as a canvas transform for Node2D
// items. Identity when there is none.
glm::mat3 cameraTransform(const nodes::SceneTree& tree, glm::vec2 viewport);

}  // namespace devibe::d2
