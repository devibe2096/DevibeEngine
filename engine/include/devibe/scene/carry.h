#pragma once
// Picking up blocks and putting them down on the grid (play mode): the player lifts the block in
// front of them, and puts it down on the grid cell in front, where it snaps and stays.

#include <optional>

#include <glm/glm.hpp>

#include "devibe/core/ecs.h"

namespace devibe::scene {

inline constexpr float kCarryCell = 1.0f;  // size of one grid cell in meters (one standard block)

// The block in front of the player that can be lifted (not people or trees, not big plates).
// When blocks are stacked, the top one comes first.
std::optional<ecs::Entity> findCarryable(ecs::Registry& registry, glm::vec3 playerPos, glm::vec3 facing,
                                         float reach = 1.6f);

// The grid cell in front of the player (cell centers are whole meters), never the player's own cell.
glm::vec2 cellInFront(glm::vec3 playerPos, glm::vec3 facing, float cell = kCarryCell);

// Where `block` would stand on that cell (on the ground or on top of other blocks).
// Empty when it cannot go there: the player is standing there, or the stack would be too high.
std::optional<glm::vec3> placeOnCell(ecs::Registry& registry, ecs::Entity block, glm::vec2 cell, glm::vec3 playerPos);

}  // namespace devibe::scene
