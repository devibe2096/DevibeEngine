#include "devibe/scene/post_volume.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "devibe/scene/components.h"
#include "devibe/scene/scene_world.h"

namespace devibe::scene {

float postVolumeWeight(const PostVolume& v, glm::vec3 boxPosition, float yawDeg, glm::vec3 boxScale, glm::vec3 point) {
  if (v.unbound) return 1.0f;
  // the box stands on its position (like every block): x and z centered, y from the bottom up
  const glm::mat4 inv = glm::inverse(shapeModelMatrix(boxPosition, yawDeg, glm::vec3{1.0f}));
  const glm::vec3 l = glm::vec3(inv * glm::vec4(point, 1.0f));
  const glm::vec3 half = 0.5f * boxScale;
  const glm::vec3 c{0.0f, half.y, 0.0f};
  const glm::vec3 outside = glm::max(glm::abs(l - c) - half, glm::vec3{0.0f});
  const float d = glm::length(outside);
  if (d <= 0.0f) return 1.0f;
  if (v.blendDistance <= 0.0f) return 0.0f;
  return std::clamp(1.0f - d / v.blendDistance, 0.0f, 1.0f);
}

render::PostProcessSettings evaluatePostVolumes(ecs::Registry& registry, glm::vec3 point) {
  struct Hit {
    const PostVolume* v;
    float weight;
  };
  std::vector<Hit> hits;
  registry.each<Transform, SceneObject, PostVolume>(
      [&](ecs::Entity, const Transform& t, const SceneObject& o, const PostVolume& v) {
        const float w = postVolumeWeight(v, t.position, o.yawDeg, o.scale, point);
        if (w > 0.0f) hits.push_back({&v, w});
      });
  std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.v->priority < b.v->priority; });
  render::PostProcessSettings s;
  for (const Hit& h : hits) s = render::lerp(s, h.v->settings, h.weight);
  return s;
}

}  // namespace devibe::scene
