#pragma once
// The 3D world as nodes: the placeable things (player, blocks, pictures, lights, post process
// volumes) are node classes, and the node tree is what gets edited and saved. The ECS world
// (what moves and draws while the game runs) is made from the tree and kept in step both ways:
//
//   push(): tree -> world   (inspector edits, parent moved, undo, a node added or removed)
//   pull(): world -> tree   (dragged in the 3D view, moved by a console command, placed with the mouse)
//
// Each side only writes what changed since the last sync, so the two never fight.

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "devibe/core/ecs.h"
#include "devibe/nodes/node.h"
#include "devibe/scene/scene_data.h"
#include "devibe/scene/scene_world.h"

namespace devibe::scene {

// Node classes of the 3D world (all extend Node3D). Safe to call more than once.
void registerWorldNodeClasses();

// The node class and enum index for a prefab kind (e.g. Cube -> "MeshInstance3D", mesh 0).
std::string worldClassOf(PrefabKind kind);
bool isWorldClass(const std::string& type);
// The world data of a node (in world space, parents applied). nullopt for other nodes.
std::optional<ObjectData> objectOfNode(const nodes::Node& node);
// Sets a node's values so that it ends up as `world` (the parent's transform is taken out).
void writeObjectToNode(nodes::Node& node, const ObjectData& world);
nodes::Node* addObjectNode(nodes::SceneTree& tree, nodes::Node* parent, const ObjectData& world);
// The whole world in tree order (for exporting and old-style lists).
std::vector<ObjectData> objectsOfTree(const nodes::SceneTree& tree);
// Old scene files (a flat list): every object becomes a child of the root.
void treeFromObjects(nodes::SceneTree& tree, const std::vector<ObjectData>& objects);
// Exactly one player: adds one when missing. Returns the player node.
nodes::Node* ensurePlayerNode(nodes::SceneTree& tree);
bool isPlayerNode(const nodes::Node& node);

class NodeWorld {
 public:
  // Throws away all object entities and makes them again from the tree.
  void rebuild(ecs::Registry& reg, const SceneAssets& assets, nodes::SceneTree& tree);
  // Tree -> world: spawns entities for new nodes, removes those whose node is gone, updates changed ones.
  void push(ecs::Registry& reg, const SceneAssets& assets, nodes::SceneTree& tree);
  // World -> tree: moved entities move their node; new entities (placed with the mouse) get a node
  // under `newParent` (root when null); destroyed entities remove their node (its children stay, moved up).
  void pull(ecs::Registry& reg, nodes::SceneTree& tree, nodes::Node* newParent = nullptr);

  ecs::Entity entityOf(nodes::NodeId id) const;
  nodes::NodeId nodeOf(ecs::Entity e) const;

 private:
  struct Link {
    ecs::Entity entity = ecs::kNullEntity;
    ObjectData nodeSide;    // the node's world data at the last sync
    ObjectData entitySide;  // the entity's data at the last sync
  };
  std::unordered_map<nodes::NodeId, Link> links_;
  std::unordered_map<ecs::Entity, nodes::NodeId> byEntity_;
  void link(nodes::NodeId id, ecs::Entity e, const ObjectData& d);
  void unlink(nodes::NodeId id);
};

}  // namespace devibe::scene
