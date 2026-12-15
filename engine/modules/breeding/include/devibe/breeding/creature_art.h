#pragma once
// Draws a creature from its genes: body, legs, ears, tail, face and the way it moves. No pictures,
// only shapes (ellipses and quads), so every gene shows. The same formulas as the Godot version
// (BreedLab, addons/breed_core/breed_painter.gd).

#include <glm/glm.hpp>

#include "devibe/breeding/genetics.h"
#include "devibe/nodes/canvas_items.h"

namespace devibe::breeding {

// pos = the feet (where it touches the ground), in the space of `xf`. scale 1 = standard size.
// t = seconds. moving = 0 (standing) .. 1 (walking). facing = 1 (right) / -1 (left).
void drawCreature(nodes::CanvasPainter& p, const glm::mat3& xf, const Genes& genes, glm::vec2 pos, float scale,
                  float t, float moving = 0.0f, int facing = 1, float alpha = 1.0f);

// How fast the legs go (radians per second): lively = fast, a high hop = slow.
float stepSpeed(const Genes& genes);
// Feet to ear tips / tail tip to nose, at scale 1 (to fit a creature into a box).
float creatureHeight(const Genes& genes);
float creatureWidth(const Genes& genes);
// How far the middle of the picture is left of the feet (the tail side is longer), at scale 1.
float creatureCenterShift(const Genes& genes);
// The body color from the hue gene.
glm::vec4 bodyColor(const Genes& genes);

}  // namespace devibe::breeding
