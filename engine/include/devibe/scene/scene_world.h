#pragma once
// The live scene: turning ObjectData into entities and back, and the rules that need to know
// about placed objects (stacking, walking on blocks, picking with the mouse, drawing).

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/core/ecs.h"
#include "devibe/render/renderer.h"
#include "devibe/scene/components.h"
#include "devibe/scene/picking.h"
#include "devibe/scene/scene_data.h"
#include "devibe/scene/systems.h"

namespace devibe::scene {

inline constexpr float kWorldHalfExtent = 20.0f;  // ground is 40 m x 40 m

struct SceneAssets {
  SceneMeshes meshes;  // billboard + ground quads
  render::MeshHandle cube, ramp, cylinder, sphere, cone;
  render::TextureHandle ground, character, tree, shadow, ring, grid;

  render::MeshHandle meshFor(PrefabShape shape) const;
  render::TextureHandle billboardTexture(PrefabKind kind) const;
};

SceneAssets createSceneAssets(render::Renderer& renderer);

// The ground plane (not a saved object).
void createGround(ecs::Registry& registry, const SceneAssets& assets);

ecs::Entity spawnObject(ecs::Registry& registry, const SceneAssets& assets, const ObjectData& data);
void applyObjectData(ecs::Registry& registry, ecs::Entity entity, const ObjectData& data);
ObjectData objectDataOf(ecs::Registry& registry, ecs::Entity entity);

std::vector<ecs::Entity> objectEntities(ecs::Registry& registry);  // in creation order
std::vector<ObjectData> collectObjects(ecs::Registry& registry);
// Replaces every placed object. Guarantees exactly one Player.
void loadObjects(ecs::Registry& registry, const SceneAssets& assets, const std::vector<ObjectData>& objects);
ecs::Entity findPlayer(ecs::Registry& registry);

glm::mat4 shapeModelMatrix(glm::vec3 position, float yawDeg, glm::vec3 scale);

// Height of the top surface at a ground point (0 = bare ground). Used to stack blocks and to
// let the player walk on floor plates and up ramps.
float surfaceHeightAt(ecs::Registry& registry, glm::vec2 xz, ecs::Entity ignore = ecs::kNullEntity);

// Moves PlayerControl entities: climbs low steps / ramps, blocked by tall blocks (slides along).
void walkOnTerrainSystem(ecs::Registry& registry, float dt, float boundsHalfExtent,
                         float stepHeight = 0.35f, float footRadius = 0.25f);

struct PickResult {
  ecs::Entity entity = ecs::kNullEntity;
  float distance = 0.0f;
};
std::optional<PickResult> pickObject(ecs::Registry& registry, const Ray& ray, float cameraYawDeg);

// Copies SceneObject values (size, color) into what gets drawn. `highlighted` glows.
void syncSceneObjects(ecs::Registry& registry, ecs::Entity highlighted, float timeSeconds);

// Draws the prototype shapes (billboards are drawn by renderSceneSystem).
void renderShapesSystem(ecs::Registry& registry, render::Renderer& renderer, const SceneAssets& assets,
                        ecs::Entity highlighted, float timeSeconds);
// Shapes with a material file are drawn with the material this gives for the file's path (an
// invalid handle: the prototype look). The material module sets it; without it nothing changes.
using MaterialResolver = std::function<render::MaterialHandle(const std::string& path)>;
void setMaterialResolver(MaterialResolver resolver);
// Post process volumes, seen only while editing: a small marker to click and a faint box.
inline constexpr float kVolumeMarkerSize = 0.5f;
void renderVolumes(ecs::Registry& registry, render::Renderer& renderer, const SceneAssets& assets,
                   ecs::Entity highlighted, float timeSeconds);
// Light sources, seen only while editing: a small marker in the light's color (and its direction).
void renderLightMarkers(ecs::Registry& registry, render::Renderer& renderer, const SceneAssets& assets,
                        ecs::Entity highlighted, float timeSeconds);
void renderSelectionRing(ecs::Registry& registry, render::Renderer& renderer, const SceneAssets& assets,
                         ecs::Entity selected);
// Half-transparent preview of an object about to be placed.
void renderGhost(render::Renderer& renderer, const SceneAssets& assets, float cameraYawDeg,
                 const ObjectData& ghost);

}  // namespace devibe::scene
