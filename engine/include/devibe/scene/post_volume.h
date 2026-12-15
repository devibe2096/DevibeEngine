#pragma once
// Post process volumes: boxes placed in the scene that change how the picture looks while the
// camera's focus point (the player) is inside them. Like Unreal's Post Process Volume:
// "unbound" ones work everywhere, a blend distance fades them in near the edge, and the higher
// priority wins where volumes overlap.

#include <glm/glm.hpp>

#include "devibe/core/ecs.h"
#include "devibe/render/post_process.h"

namespace devibe::scene {

struct PostVolume {
  render::PostProcessSettings settings;
  bool unbound = false;        // affects the whole scene, wherever you are
  float blendDistance = 1.0f;  // meters outside the box over which it fades in
  int priority = 0;            // higher is applied later (on top)

  bool operator==(const PostVolume&) const = default;
};

// How much a volume counts at a point: 1 inside, falling to 0 at blendDistance outside.
float postVolumeWeight(const PostVolume& v, glm::vec3 boxPosition, float yawDeg, glm::vec3 boxScale, glm::vec3 point);

// The settings at a point, from every volume in the scene (defaults when there are none).
render::PostProcessSettings evaluatePostVolumes(ecs::Registry& registry, glm::vec3 point);

}  // namespace devibe::scene
