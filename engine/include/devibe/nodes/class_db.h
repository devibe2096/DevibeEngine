#pragma once
// Node classes and their properties (like Godot's ClassDB).
//
// A node class is pure data: a name, the class it extends, and the list of properties with their
// default values and editing hints. The inspector shows any node by reading this list, so a new
// node type needs no editor code. Feature modules (ui, 2d, animation ...) add their classes with
// registerClass() at startup; the core knows only Node, Node3D and Node2D.
//
// Later, for an Unreal-like "actor + components" view, a component is just a child node whose
// class has family Component: the inspector can show those children's properties under the actor.

#include <functional>
#include <string>
#include <vector>

#include "devibe/nodes/value.h"

namespace devibe::nodes {

enum class Hint : std::uint8_t {
  None,
  Range,      // min / max / step
  Enum,       // int index into enumNames
  Multiline,  // long text
  File,       // a path inside the project (filter = extensions, e.g. ".png;.jpg")
  Hidden,     // saved but not shown
};

struct PropertyInfo {
  std::string name;  // snake_case like Godot: "position", "rotation_degrees"
  ValueType type = ValueType::Float;
  Value def = 0.0f;
  Hint hint = Hint::None;
  float min = 0.0f, max = 0.0f, step = 0.0f;
  std::vector<std::string> enumNames;
  std::string filter;   // Hint::File
  std::string group;    // the inspector puts properties of one group under one heading
  std::string labelJa;  // shown in the inspector when the UI is Japanese (empty = name)
  // Called by Node::set after the value really changed (e.g. an anchor preset moves the anchors).
  std::function<void(class Node&)> onChanged;
};

// How a node lives in the editor: which view shows it and how it is moved.
enum class Family : std::uint8_t {
  Other,      // no position (Node, Timer, AnimationPlayer ...)
  Spatial3D,  // Node3D and below: 3D view, position / rotation / scale in meters / degrees
  Canvas2D,   // Node2D and below: 2D view, pixels
  Control,    // UI: anchors and offsets, laid out by containers
  Component,  // reserved for an Unreal-like actor + components view
};

struct ClassInfo {
  std::string name;
  std::string parent;  // empty only for "Node"
  std::string labelJa;
  std::string descriptionJa;
  std::string module = "core";  // which module registered it (FEATURES.md)
  Family family = Family::Other;
  bool canCreate = true;  // listed in "add child node"
  std::vector<PropertyInfo> properties;  // only the ones this class adds
};

class ClassDB {
 public:
  // The one shared list. The core classes are always there.
  static ClassDB& instance();

  // Adds or replaces a class. The parent must already exist.
  bool registerClass(ClassInfo info);
  const ClassInfo* find(const std::string& name) const;
  bool exists(const std::string& name) const { return find(name) != nullptr; }
  // True when `cls` is `base` or extends it. Unknown classes count as "Node".
  bool isA(const std::string& cls, const std::string& base) const;
  Family family(const std::string& cls) const;
  // All properties of a class, the ones from "Node" first.
  std::vector<const PropertyInfo*> properties(const std::string& cls) const;
  const PropertyInfo* property(const std::string& cls, const std::string& prop) const;
  std::vector<const ClassInfo*> classes() const;  // in registration order
  // The classes that directly extend `cls`.
  std::vector<const ClassInfo*> children(const std::string& cls) const;

 private:
  ClassDB();
  std::vector<ClassInfo> classes_;
};

// Shorthand for building property lists.
PropertyInfo prop(std::string name, Value def, std::string labelJa = {}, std::string group = {});
PropertyInfo rangeProp(std::string name, float def, float min, float max, float step, std::string labelJa = {},
                       std::string group = {});
PropertyInfo enumProp(std::string name, int def, std::vector<std::string> names, std::string labelJa = {},
                      std::string group = {});

}  // namespace devibe::nodes
