#pragma once
// The node tree (like Godot): a scene is one root node with child nodes, and every thing in it
// (3D objects, 2D sprites, UI controls, timers ...) is a node. A node has a class (ClassDB),
// a name unique among its siblings, and property values that differ from the class defaults.

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "devibe/nodes/class_db.h"
#include "devibe/nodes/value.h"

namespace devibe::nodes {

using NodeId = std::uint64_t;
inline constexpr NodeId kNoNode = 0;

class SceneTree;
struct TreeJson;

class Node {
 public:
  NodeId id() const { return id_; }
  const std::string& type() const { return type_; }
  const std::string& name() const { return name_; }
  Node* parent() const { return parent_; }
  const std::vector<std::unique_ptr<Node>>& children() const { return children_; }
  std::size_t childCount() const { return children_.size(); }
  Node* child(std::size_t i) const { return i < children_.size() ? children_[i].get() : nullptr; }
  Node* findChild(const std::string& name) const;
  int indexInParent() const;
  bool isA(const std::string& base) const { return ClassDB::instance().isA(type_, base); }
  Family family() const { return ClassDB::instance().family(type_); }
  bool isAncestorOf(const Node& other) const;
  // "Scene/Player/Hand" (from the root, names joined by '/').
  std::string path() const;

  // Property value: the set one, else the class default, else false.
  Value get(const std::string& prop) const;
  bool getBool(const std::string& prop) const;
  int getInt(const std::string& prop) const;
  float getFloat(const std::string& prop) const;
  std::string getString(const std::string& prop) const;
  glm::vec2 getVec2(const std::string& prop) const;
  glm::vec3 getVec3(const std::string& prop) const;
  glm::vec4 getColor(const std::string& prop) const;

  // Sets a value (converted to the property's kind). Unknown properties are kept as they are,
  // so data from a module that is switched off is not lost. Setting the default removes the override.
  void set(const std::string& prop, Value v);
  void reset(const std::string& prop) { values_.erase(prop); ++revision_; }
  bool isSet(const std::string& prop) const { return values_.count(prop) != 0; }
  const std::map<std::string, Value>& values() const { return values_; }

  // Extra data a module keeps with the node (a JSON object as text), saved as it is.
  std::string payload;
  // Bumped on every change of a property (systems use it to see what to update).
  std::uint64_t revision() const { return revision_; }
  // Anything an engine system wants to remember about the node while it runs (not saved).
  std::uint64_t runtimeHandle = 0;

 private:
  friend class SceneTree;
  friend struct TreeJson;
  NodeId id_ = kNoNode;
  std::string type_;
  std::string name_;
  Node* parent_ = nullptr;
  std::vector<std::unique_ptr<Node>> children_;
  std::map<std::string, Value> values_;
  std::uint64_t revision_ = 0;
};

class SceneTree {
 public:
  SceneTree();
  explicit SceneTree(const std::string& rootType, const std::string& rootName = {});

  // Empties the tree: only a new root is left.
  void clear(const std::string& rootType = "Node3D", const std::string& rootName = {});
  Node& root() { return *root_; }
  const Node& root() const { return *root_; }

  Node* find(NodeId id) const;
  Node* findByPath(const std::string& path) const;  // "Scene/Player" or "Player" (from the root)
  std::vector<Node*> all() const;                   // root first, then depth first (tree order)
  void forEach(const std::function<void(Node&)>& f) const;
  std::size_t size() const { return byId_.size(); }

  // Adds a new node. The name is made unique among the siblings ("Cube", "Cube2" ...).
  // index -1 = last. Returns nullptr when the class is unknown or the parent is not in the tree.
  Node* create(const std::string& type, Node* parent, const std::string& name = {}, int index = -1);
  // Removes a node with all its children. The root cannot be removed.
  bool remove(NodeId id);
  // Moves a node under another parent (not under itself or its children). index -1 = last.
  bool reparent(NodeId id, NodeId newParent, int index = -1);
  bool moveTo(NodeId id, int index);  // order among the siblings
  bool rename(NodeId id, const std::string& name);
  // Copies a node with its children (new ids), placed right after the original.
  Node* duplicate(NodeId id);
  // Changes a node's class, keeping its values, children and id (Godot's "Change Type").
  bool changeType(NodeId id, const std::string& type);

  // Saving: the whole tree as JSON text ({"format":"devibe-nodes", ...}).
  std::string toJson() const;
  // Reads a tree written by toJson(). Unknown classes are kept (shown as plain nodes).
  bool fromJson(const std::string& text, std::string* error = nullptr);
  // A copy of one node with its children as JSON (for copy / paste and saving a branch as a scene).
  std::string branchToJson(NodeId id) const;
  Node* pasteBranch(const std::string& json, Node* parent, int index = -1);

  // Bumped on every change of the tree's shape (add / remove / move / rename).
  std::uint64_t structureRevision() const { return structureRevision_; }

  std::string uniqueChildName(const Node& parent, const std::string& wanted, const Node* except = nullptr) const;

 private:
  std::unique_ptr<Node> makeNode(const std::string& type, const std::string& name);
  void index(Node& n);
  void unindex(Node& n);
  NodeId nextId_ = 1;
  std::unique_ptr<Node> root_;
  std::map<NodeId, Node*> byId_;
  std::uint64_t structureRevision_ = 0;
  friend struct TreeJson;
};

// Undo / redo of a tree: each step is the whole tree as JSON (simple and always right).
class TreeHistory {
 public:
  void reset(std::string current);
  void commit(std::string current);  // after an edit; ignored when nothing changed
  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }
  const std::string& undo();
  const std::string& redo();
  const std::string& current() const { return current_; }
  std::size_t undoSteps() const { return undo_.size(); }

 private:
  static constexpr std::size_t kMaxSteps = 200;
  std::string current_;
  std::vector<std::string> undo_, redo_;
};

}  // namespace devibe::nodes
