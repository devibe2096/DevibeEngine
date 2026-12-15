#include "devibe/scene/prefabs.h"

#include <array>

namespace devibe::scene {
namespace {

constexpr glm::vec4 kWhite{1.0f};

constexpr std::array<PrefabInfo, static_cast<std::size_t>(PrefabKind::Count)> kPrefabs{{
    {PrefabKind::Player, "player", "プレイヤー", "Player", PrefabShape::Billboard, {1, 1, 1}, kWhite, {1.0f, 1.5f}, false},
    {PrefabKind::Character, "character", "紙の人", "Paper person", PrefabShape::Billboard, {1, 1, 1}, kWhite, {1.0f, 1.5f}, true},
    {PrefabKind::Tree, "tree", "木", "Tree", PrefabShape::Billboard, {1, 1, 1}, kWhite, {1.6f, 2.4f}, true},
    {PrefabKind::Cube, "cube", "立方体", "Cube", PrefabShape::Box, {1, 1, 1}, {0.96f, 0.66f, 0.38f, 1}, {1, 1}, true},
    {PrefabKind::Plate, "plate", "床板", "Floor plate", PrefabShape::Box, {2, 0.2f, 2}, {0.78f, 0.82f, 0.90f, 1}, {1, 1}, true},
    {PrefabKind::Ramp, "ramp", "坂", "Ramp", PrefabShape::Ramp, {1, 1, 2}, {0.98f, 0.85f, 0.42f, 1}, {1, 1}, true},
    {PrefabKind::Cylinder, "cylinder", "円柱", "Cylinder", PrefabShape::Cylinder, {1, 1, 1}, {0.45f, 0.78f, 0.76f, 1}, {1, 1}, true},
    {PrefabKind::Sphere, "sphere", "球", "Sphere", PrefabShape::Sphere, {1, 1, 1}, {0.94f, 0.58f, 0.66f, 1}, {1, 1}, true},
    {PrefabKind::Cone, "cone", "円錐", "Cone", PrefabShape::Cone, {1, 1, 1}, {0.66f, 0.58f, 0.90f, 1}, {1, 1}, true},
    {PrefabKind::DirtBlock, "dirt_block", "土ブロック", "Dirt block", PrefabShape::Box, {1, 1, 1}, kWhite, {1, 1}, true,
     render::SurfaceMaterial::Dirt},
    {PrefabKind::GrassBlock, "grass_block", "草ブロック", "Grass block", PrefabShape::Box, {1, 1, 1}, kWhite, {1, 1}, true,
     render::SurfaceMaterial::Grass},
    {PrefabKind::PostVolume, "post_volume", "見た目の箱（ポストプロセス）", "Post process volume", PrefabShape::Volume,
     {6, 3, 6}, {0.70f, 0.45f, 1.0f, 1}, {1, 1}, true},
    {PrefabKind::DirectionalLight, "directional_light", "太陽光（ディレクショナル）", "Directional light", PrefabShape::Light,
     {1, 1, 1}, {1.0f, 0.85f, 0.35f, 1}, {1, 1}, true},
    {PrefabKind::PointLight, "point_light", "ポイントライト", "Point light", PrefabShape::Light, {1, 1, 1},
     {1.0f, 0.72f, 0.40f, 1}, {1, 1}, true},
    {PrefabKind::SpotLight, "spot_light", "スポットライト", "Spot light", PrefabShape::Light, {1, 1, 1},
     {0.75f, 0.85f, 1.0f, 1}, {1, 1}, true},
    {PrefabKind::SkyLight, "sky_light", "空の光（スカイライト）", "Sky light", PrefabShape::Light, {1, 1, 1},
     {0.60f, 0.80f, 1.0f, 1}, {1, 1}, true},
}};

}  // namespace

std::span<const PrefabInfo> allPrefabs() { return kPrefabs; }

const PrefabInfo& prefabInfo(PrefabKind kind) {
  return kPrefabs[static_cast<std::size_t>(kind)];
}

std::optional<PrefabKind> prefabFromId(std::string_view id) {
  for (const PrefabInfo& p : kPrefabs)
    if (id == p.id) return p.kind;
  return std::nullopt;
}

}  // namespace devibe::scene
