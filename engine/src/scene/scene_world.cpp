#include "devibe/scene/scene_world.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include "devibe/scene/procedural.h"

namespace devibe::scene {
namespace {

std::uint64_t g_nextSerial = 1;

MaterialResolver& materialResolver() {
  static MaterialResolver r;
  return r;
}

render::TextureHandle upload(render::Renderer& r, const Image& img, bool repeat, bool pixelated) {
  render::TextureDesc d;
  d.width = img.width;
  d.height = img.height;
  d.rgba = img.rgba.data();
  d.repeat = repeat;
  d.pixelated = pixelated;
  return r.createTexture(d);
}

render::MeshHandle upload(render::Renderer& r, const MeshData& m) {
  return r.createMesh(m.vertices, m.indices);
}

glm::vec4 highlightTint(glm::vec4 color, float time) {
  const float pulse = 0.25f + 0.15f * std::sin(time * 6.0f);
  return glm::vec4(glm::mix(glm::vec3(color), glm::vec3{1.0f, 0.92f, 0.45f}, pulse), color.a);
}

// Height of one solid object's top at a world point, or nothing when the point is outside it.
std::optional<float> topOf(const Transform& t, const SceneObject& o, glm::vec2 xz) {
  const PrefabShape shape = prefabInfo(o.kind).shape;
  if (!isSolidShape(shape)) return std::nullopt;
  const glm::mat4 inv = glm::inverse(shapeModelMatrix(t.position, o.yawDeg, o.scale));
  const glm::vec3 l = glm::vec3(inv * glm::vec4(xz.x, t.position.y, xz.y, 1.0f));
  const float r2 = l.x * l.x + l.z * l.z;
  const float base = t.position.y;
  const float h = o.scale.y;
  switch (shape) {
    case PrefabShape::Box:
      if (std::abs(l.x) <= 0.5f && std::abs(l.z) <= 0.5f) return base + h;
      return std::nullopt;
    case PrefabShape::Ramp:
      if (std::abs(l.x) <= 0.5f && std::abs(l.z) <= 0.5f)
        return base + h * std::clamp(0.5f - l.z, 0.0f, 1.0f);
      return std::nullopt;
    case PrefabShape::Cylinder:
      if (r2 <= 0.25f) return base + h;
      return std::nullopt;
    case PrefabShape::Sphere:
      if (r2 <= 0.25f) return base + h * (0.5f + std::sqrt(0.25f - r2));
      return std::nullopt;
    case PrefabShape::Cone:
      if (r2 <= 0.25f) return base + h * (1.0f - 2.0f * std::sqrt(r2));
      return std::nullopt;
    case PrefabShape::Billboard:
    case PrefabShape::Volume:
    case PrefabShape::Light:
      break;
  }
  return std::nullopt;
}

}  // namespace

render::MeshHandle SceneAssets::meshFor(PrefabShape shape) const {
  switch (shape) {
    case PrefabShape::Box: return cube;
    case PrefabShape::Ramp: return ramp;
    case PrefabShape::Cylinder: return cylinder;
    case PrefabShape::Sphere: return sphere;
    case PrefabShape::Cone: return cone;
    case PrefabShape::Volume: return cube;
    case PrefabShape::Light: return sphere;
    case PrefabShape::Billboard: return meshes.billboardQuad;
  }
  return cube;
}

render::TextureHandle SceneAssets::billboardTexture(PrefabKind kind) const {
  return kind == PrefabKind::Tree ? tree : character;
}

SceneAssets createSceneAssets(render::Renderer& r) {
  SceneAssets a;
  a.meshes.billboardQuad = upload(r, makeBillboardQuad());
  a.meshes.groundQuad = upload(r, makeGroundQuad());
  a.cube = upload(r, makeCubeMesh());
  a.ramp = upload(r, makeRampMesh());
  a.cylinder = upload(r, makeCylinderMesh());
  a.sphere = upload(r, makeSphereMesh());
  a.cone = upload(r, makeConeMesh());
  a.ground = upload(r, makeCheckerImage(), true, true);
  a.character = upload(r, makePaperCharacterImage(), false, true);
  a.tree = upload(r, makePaperTreeImage(), false, true);
  a.shadow = upload(r, makeShadowImage(), false, false);
  a.ring = upload(r, makeRingImage(), false, false);
  a.grid = upload(r, makePrototypeGridImage(), true, false);
  return a;
}

void createGround(ecs::Registry& registry, const SceneAssets& assets) {
  const ecs::Entity ground = registry.create();
  registry.emplace<StaticMesh>(
      ground, assets.meshes.groundQuad, assets.ground,
      glm::scale(glm::mat4{1.0f}, glm::vec3{kWorldHalfExtent * 2.0f, 1.0f, kWorldHalfExtent * 2.0f}),
      glm::vec2{kWorldHalfExtent, kWorldHalfExtent}, glm::vec4{1.0f});
}

ecs::Entity spawnObject(ecs::Registry& registry, const SceneAssets& assets, const ObjectData& data) {
  const PrefabInfo& info = prefabInfo(data.kind);
  const ecs::Entity e = registry.create();
  registry.emplace<Transform>(e, data.position);
  SceneObject so;
  so.kind = data.kind;
  so.serial = g_nextSerial++;
  registry.emplace<SceneObject>(e, so);
  if (info.shape == PrefabShape::Billboard) {
    Billboard b;
    b.texture = assets.billboardTexture(data.kind);
    if (data.kind == PrefabKind::Player) {
      b.faceMovement = true;
      b.hopHeight = 0.12f;
      registry.emplace<Velocity>(e);
      registry.emplace<PlayerControl>(e);
    }
    registry.emplace<Billboard>(e, b);
    registry.emplace<GroundShadow>(e, assets.shadow, 0.45f);
  }
  if (info.shape == PrefabShape::Volume) registry.emplace<PostVolume>(e);
  if (info.shape == PrefabShape::Light) registry.emplace<Light>(e, defaultLight(lightTypeOf(data.kind)));
  applyObjectData(registry, e, data);
  return e;
}

void applyObjectData(ecs::Registry& registry, ecs::Entity e, const ObjectData& data) {
  registry.get<Transform>(e).position = data.position;
  SceneObject& so = registry.get<SceneObject>(e);
  so.yawDeg = data.yawDeg;
  so.scale = glm::max(data.scale, glm::vec3{0.05f});
  so.color = data.color;
  so.material = data.material;
  if (auto* v = registry.tryGet<PostVolume>(e)) *v = data.volume;
  if (auto* l = registry.tryGet<Light>(e)) {
    *l = data.light;
    l->type = lightTypeOf(data.kind);
  }
}

ObjectData objectDataOf(ecs::Registry& registry, ecs::Entity e) {
  const SceneObject& so = registry.get<SceneObject>(e);
  ObjectData d;
  d.kind = so.kind;
  d.position = registry.get<Transform>(e).position;
  d.yawDeg = so.yawDeg;
  d.scale = so.scale;
  d.color = so.color;
  d.material = so.material;
  if (const auto* v = registry.tryGet<PostVolume>(e)) d.volume = *v;
  if (const auto* l = registry.tryGet<Light>(e)) d.light = *l;
  return d;
}

std::vector<ecs::Entity> objectEntities(ecs::Registry& registry) {
  std::vector<std::pair<std::uint64_t, ecs::Entity>> list;
  registry.each<SceneObject>([&](ecs::Entity e, const SceneObject& so) { list.emplace_back(so.serial, e); });
  std::sort(list.begin(), list.end());
  std::vector<ecs::Entity> out;
  out.reserve(list.size());
  for (const auto& item : list) out.push_back(item.second);
  return out;
}

std::vector<ObjectData> collectObjects(ecs::Registry& registry) {
  std::vector<ObjectData> out;
  for (ecs::Entity e : objectEntities(registry)) out.push_back(objectDataOf(registry, e));
  return out;
}

void loadObjects(ecs::Registry& registry, const SceneAssets& assets, const std::vector<ObjectData>& objects) {
  for (ecs::Entity e : objectEntities(registry)) registry.destroy(e);
  bool havePlayer = false;
  for (const ObjectData& o : objects) {
    if (o.kind == PrefabKind::Player) {
      if (havePlayer) continue;  // only one player
      havePlayer = true;
    }
    spawnObject(registry, assets, o);
  }
  if (!havePlayer) spawnObject(registry, assets, makeDefaultObject(PrefabKind::Player));
}

ecs::Entity findPlayer(ecs::Registry& registry) {
  ecs::Entity found = ecs::kNullEntity;
  registry.each<SceneObject>([&](ecs::Entity e, const SceneObject& so) {
    if (so.kind == PrefabKind::Player) found = e;
  });
  return found;
}

glm::mat4 shapeModelMatrix(glm::vec3 position, float yawDeg, glm::vec3 scale) {
  glm::mat4 m = glm::translate(glm::mat4{1.0f}, position);
  m = glm::rotate(m, glm::radians(yawDeg), glm::vec3{0.0f, 1.0f, 0.0f});
  return glm::scale(m, scale);
}

float surfaceHeightAt(ecs::Registry& registry, glm::vec2 xz, ecs::Entity ignore) {
  float best = 0.0f;
  registry.each<Transform, SceneObject>([&](ecs::Entity e, const Transform& t, const SceneObject& o) {
    if (e == ignore || registry.has<Carried>(e)) return;
    if (const auto top = topOf(t, o, xz)) best = std::max(best, *top);
  });
  return best;
}

void walkOnTerrainSystem(ecs::Registry& registry, float dt, float bounds, float stepHeight, float footRadius) {
  std::vector<ecs::Entity> walkers;
  registry.each<PlayerControl>([&](ecs::Entity e, const PlayerControl&) { walkers.push_back(e); });
  for (ecs::Entity e : walkers) {
    if (!registry.has<Transform>(e) || !registry.has<Velocity>(e)) continue;
    glm::vec3 pos = registry.get<Transform>(e).position;
    const glm::vec3 delta = registry.get<Velocity>(e).value * dt;

    auto heightUnderFeet = [&](glm::vec2 p) {
      float h = surfaceHeightAt(registry, p, e);
      for (const glm::vec2 off : {glm::vec2{1, 0}, glm::vec2{-1, 0}, glm::vec2{0, 1}, glm::vec2{0, -1}})
        h = std::max(h, surfaceHeightAt(registry, p + off * footRadius, e));
      return h;
    };
    auto tryMove = [&](glm::vec2 target) {
      target = glm::clamp(target, glm::vec2{-bounds}, glm::vec2{bounds});
      const float h = heightUnderFeet(target);
      if (h > pos.y + stepHeight) return false;  // a wall: too high to step on
      pos = {target.x, h, target.y};
      return true;
    };

    const glm::vec2 here{pos.x, pos.z};
    if (!tryMove(here + glm::vec2{delta.x, delta.z})) {
      if (!tryMove(here + glm::vec2{delta.x, 0.0f})) tryMove(here + glm::vec2{0.0f, delta.z});
    }
    registry.get<Transform>(e).position = pos;
  }
}

std::optional<PickResult> pickObject(ecs::Registry& registry, const Ray& ray, float cameraYawDeg) {
  std::optional<PickResult> best;
  registry.each<Transform, SceneObject>([&](ecs::Entity e, const Transform& t, const SceneObject& o) {
    const PrefabInfo& info = prefabInfo(o.kind);
    std::optional<float> hit;
    if (info.shape == PrefabShape::Billboard) {
      const glm::vec2 size = info.billboardSize * glm::vec2{o.scale.x, o.scale.y};
      hit = intersectBox(ray, billboardMatrix(t.position, size, cameraYawDeg, false),
                         {-0.5f, 0.0f, -0.08f}, {0.5f, 1.0f, 0.08f});
    } else if (info.shape == PrefabShape::Volume || info.shape == PrefabShape::Light) {
      // only the small marker in the middle of the floor: clicks inside the box reach other things
      hit = intersectBox(ray, shapeModelMatrix(t.position, o.yawDeg, glm::vec3{kVolumeMarkerSize}),
                         {-0.5f, 0.0f, -0.5f}, {0.5f, 1.0f, 0.5f});
    } else {
      hit = intersectBox(ray, shapeModelMatrix(t.position, o.yawDeg, o.scale), {-0.5f, 0.0f, -0.5f},
                         {0.5f, 1.0f, 0.5f});
    }
    if (hit && (!best || *hit < best->distance)) best = PickResult{e, *hit};
  });
  return best;
}

void syncSceneObjects(ecs::Registry& registry, ecs::Entity highlighted, float time) {
  registry.each<SceneObject, Billboard>([&](ecs::Entity e, const SceneObject& o, Billboard& b) {
    const PrefabInfo& info = prefabInfo(o.kind);
    b.size = info.billboardSize * glm::vec2{o.scale.x, o.scale.y};
    b.tint = e == highlighted ? highlightTint(o.color, time) : o.color;
    if (auto* s = registry.tryGet<GroundShadow>(e)) s->radius = info.billboardSize.x * 0.45f * o.scale.x;
  });
}

void renderShapesSystem(ecs::Registry& registry, render::Renderer& renderer, const SceneAssets& assets,
                        ecs::Entity highlighted, float time) {
  registry.each<Transform, SceneObject>([&](ecs::Entity e, const Transform& t, const SceneObject& o) {
    const PrefabShape shape = prefabInfo(o.kind).shape;
    if (!isSolidShape(shape)) return;
    render::DrawItem item;
    item.mesh = assets.meshFor(shape);
    item.texture = assets.grid;
    item.model = shapeModelMatrix(t.position, o.yawDeg, o.scale);
    item.tint = e == highlighted ? highlightTint(o.color, time) : o.color;
    item.lit = true;
    item.material = prefabInfo(o.kind).material;
    if (!o.material.empty() && materialResolver()) item.graph = materialResolver()(o.material);
    renderer.submit(item);
  });
}

void setMaterialResolver(MaterialResolver resolver) { materialResolver() = std::move(resolver); }

void renderVolumes(ecs::Registry& registry, render::Renderer& renderer, const SceneAssets& assets,
                   ecs::Entity highlighted, float time) {
  registry.each<Transform, SceneObject, PostVolume>(
      [&](ecs::Entity e, const Transform& t, const SceneObject& o, const PostVolume& v) {
        const glm::vec4 c = e == highlighted ? highlightTint(o.color, time) : o.color;
        render::DrawItem marker;  // the part you click
        marker.mesh = assets.cube;
        marker.texture = assets.grid;
        marker.model = shapeModelMatrix(t.position, o.yawDeg, glm::vec3{kVolumeMarkerSize});
        marker.tint = c;
        marker.lit = true;
        renderer.submit(marker);
        render::DrawItem box;  // the area it covers (faint; fainter still when it covers everything)
        box.mesh = assets.cube;
        box.texture = assets.grid;
        box.model = shapeModelMatrix(t.position, o.yawDeg, o.scale);
        box.tint = glm::vec4(glm::vec3(c), v.unbound ? 0.06f : 0.16f);
        box.blend = render::BlendMode::Alpha;
        box.lit = true;
        renderer.submit(box);
      });
}

void renderLightMarkers(ecs::Registry& registry, render::Renderer& renderer, const SceneAssets& assets,
                        ecs::Entity highlighted, float time) {
  registry.each<Transform, SceneObject, Light>([&](ecs::Entity e, const Transform& t, const SceneObject& o, const Light& l) {
    const glm::vec4 c = glm::vec4(glm::min(l.color, glm::vec3{1.0f}), 1.0f);
    render::DrawItem m;  // a small glowing ball (a box for the sun, a flat disc for the sky)
    m.texture = assets.grid;
    m.tint = e == highlighted ? highlightTint(c, time) : c;
    const float s = kVolumeMarkerSize;
    switch (l.type) {
      case LightType::Directional: m.mesh = assets.cube; break;
      case LightType::Sky: m.mesh = assets.cylinder; break;
      default: m.mesh = assets.sphere; break;
    }
    m.model = shapeModelMatrix(t.position, o.yawDeg, l.type == LightType::Sky ? glm::vec3{s * 1.4f, s * 0.25f, s * 1.4f} : glm::vec3{s});
    renderer.submit(m);
    if (l.type == LightType::Directional || l.type == LightType::Spot) {
      // a thin stick showing which way it shines
      const glm::vec3 d = lightDirection(o.yawDeg, l.pitchDeg);
      const glm::vec3 from = t.position + glm::vec3{0.0f, 0.5f * s, 0.0f};
      const float len = 1.4f;
      const glm::vec3 up = std::abs(d.y) > 0.99f ? glm::vec3{1, 0, 0} : glm::vec3{0, 1, 0};
      const glm::vec3 x = glm::normalize(glm::cross(up, d)), y = glm::cross(d, x);
      glm::mat4 mm{1.0f};
      mm[0] = glm::vec4(x * 0.06f, 0.0f);
      mm[1] = glm::vec4(d * len, 0.0f);   // the cube's 0..1 height runs along the direction
      mm[2] = glm::vec4(y * 0.06f, 0.0f);
      mm[3] = glm::vec4(from, 1.0f);
      render::DrawItem stick = m;
      stick.mesh = assets.cube;
      stick.model = mm;
      renderer.submit(stick);
    }
  });
}

void renderSelectionRing(ecs::Registry& registry, render::Renderer& renderer, const SceneAssets& assets,
                         ecs::Entity selected) {
  if (!registry.valid(selected) || !registry.has<SceneObject>(selected)) return;
  const SceneObject& o = registry.get<SceneObject>(selected);
  const glm::vec3 pos = registry.get<Transform>(selected).position;
  const PrefabInfo& info = prefabInfo(o.kind);
  const float radius = info.shape == PrefabShape::Billboard
                           ? info.billboardSize.x * o.scale.x * 0.6f
                           : 0.72f * std::max(o.scale.x, o.scale.z) + 0.2f;
  render::DrawItem item;
  item.mesh = assets.meshes.groundQuad;
  item.texture = assets.ring;
  item.model = glm::scale(glm::translate(glm::mat4{1.0f}, pos + glm::vec3{0.0f, 0.03f, 0.0f}),
                          glm::vec3{radius * 2.0f, 1.0f, radius * 2.0f});
  item.tint = {1.0f, 0.82f, 0.2f, 1.0f};
  item.blend = render::BlendMode::Alpha;
  renderer.submit(item);
}

void renderGhost(render::Renderer& renderer, const SceneAssets& assets, float cameraYawDeg,
                 const ObjectData& ghost) {
  const PrefabInfo& info = prefabInfo(ghost.kind);
  render::DrawItem item;
  item.blend = render::BlendMode::Alpha;
  item.tint = glm::vec4(glm::vec3(ghost.color), 0.55f);
  if (info.shape == PrefabShape::Billboard) {
    item.mesh = assets.meshes.billboardQuad;
    item.texture = assets.billboardTexture(ghost.kind);
    item.model = billboardMatrix(ghost.position, info.billboardSize * glm::vec2{ghost.scale.x, ghost.scale.y},
                                 cameraYawDeg, false);
  } else {
    item.mesh = assets.meshFor(info.shape);
    item.texture = assets.grid;
    item.model = shapeModelMatrix(ghost.position, ghost.yawDeg, ghost.scale);
    item.lit = true;
    item.material = info.material;
  }
  renderer.submit(item);
}

}  // namespace devibe::scene
