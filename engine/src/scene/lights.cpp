#include "devibe/scene/lights.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "devibe/scene/components.h"

namespace devibe::scene {

LightType lightTypeOf(PrefabKind kind) {
  switch (kind) {
    case PrefabKind::DirectionalLight: return LightType::Directional;
    case PrefabKind::SpotLight: return LightType::Spot;
    case PrefabKind::SkyLight: return LightType::Sky;
    default: return LightType::Point;
  }
}

Light defaultLight(LightType type) {
  Light l;
  l.type = type;
  switch (type) {
    case LightType::Directional:
      l.color = {1.0f, 0.96f, 0.88f};
      l.intensity = 1.0f;
      l.pitchDeg = -50.0f;
      break;
    case LightType::Point:
      l.color = {1.0f, 0.72f, 0.40f};
      l.intensity = 1.5f;
      l.range = 6.0f;
      break;
    case LightType::Spot:
      l.color = {0.75f, 0.85f, 1.0f};
      l.intensity = 2.0f;
      l.range = 10.0f;
      l.pitchDeg = -70.0f;
      break;
    case LightType::Sky:
      l.color = {0.85f, 0.92f, 1.0f};
      l.intensity = 1.0f;
      break;
  }
  return l;
}

glm::vec3 lightDirection(float yawDeg, float pitchDeg) {
  // yaw 0 points toward -Z (the same "forward" as placed objects), positive yaw turns toward +X
  const float yaw = glm::radians(yawDeg), pitch = glm::radians(pitchDeg);
  return glm::normalize(glm::vec3{std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)});
}

render::SceneLights collectLights(ecs::Registry& registry, glm::vec3 focus) {
  render::SceneLights out;
  bool haveSun = false, haveSky = false;
  struct Near {
    float distance;
    render::LocalLight light;
  };
  std::vector<Near> locals;
  registry.each<Transform, SceneObject, Light>([&](ecs::Entity, const Transform& t, const SceneObject& o, const Light& l) {
    const glm::vec3 c = l.color * l.intensity;
    switch (l.type) {
      case LightType::Directional:
        // the first sun replaces the built-in one; more suns add up
        if (!haveSun) {
          out.sunColor = glm::vec3{0.0f};
          haveSun = true;
        }
        out.sunColor += c;
        out.sunDirection = -lightDirection(o.yawDeg, l.pitchDeg);  // toward the light
        out.sunShadows = l.castShadows;
        out.shadowStrength = l.shadowStrength;
        out.shadowDistance = l.shadowDistance;
        out.shadowSoftness = l.shadowSoftness;
        out.shadowFocus = focus;
        break;
      case LightType::Sky:
        if (!haveSky) {
          out.skyColor = glm::vec3{0.0f};
          out.groundColor = glm::vec3{0.0f};
          haveSky = true;
        }
        out.skyColor += c;
        out.groundColor += l.groundColor * l.intensity;
        break;
      case LightType::Point:
      case LightType::Spot: {
        render::LocalLight ll;
        ll.position = t.position;
        ll.color = c;
        ll.range = std::max(l.range, 0.1f);
        ll.spot = l.type == LightType::Spot;
        ll.direction = lightDirection(o.yawDeg, l.pitchDeg);
        ll.cosInner = std::cos(glm::radians(std::min(l.innerDeg, l.outerDeg)));
        ll.cosOuter = std::cos(glm::radians(l.outerDeg));
        locals.push_back({glm::distance(t.position, focus) - ll.range, ll});
        break;
      }
    }
  });
  std::stable_sort(locals.begin(), locals.end(), [](const Near& a, const Near& b) { return a.distance < b.distance; });
  for (const Near& n : locals) {
    if (out.locals.size() >= render::kMaxLocalLights) break;
    out.locals.push_back(n.light);
  }
  return out;
}

}  // namespace devibe::scene
