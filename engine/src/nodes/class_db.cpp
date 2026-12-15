#include "devibe/nodes/class_db.h"

#include <algorithm>
#include <cmath>

namespace devibe::nodes {

const char* valueTypeName(ValueType t) {
  switch (t) {
    case ValueType::Bool: return "bool";
    case ValueType::Int: return "int";
    case ValueType::Float: return "float";
    case ValueType::String: return "string";
    case ValueType::Vec2: return "vec2";
    case ValueType::Vec3: return "vec3";
    case ValueType::Color: return "color";
  }
  return "?";
}

Value defaultValue(ValueType t) {
  switch (t) {
    case ValueType::Bool: return false;
    case ValueType::Int: return 0;
    case ValueType::Float: return 0.0f;
    case ValueType::String: return std::string{};
    case ValueType::Vec2: return glm::vec2{0.0f};
    case ValueType::Vec3: return glm::vec3{0.0f};
    case ValueType::Color: return glm::vec4{1.0f};
  }
  return false;
}

bool convertValue(const Value& in, ValueType to, Value& out) {
  const ValueType from = typeOf(in);
  if (from == to) {
    out = in;
    return true;
  }
  auto num = [&](float& f) {
    if (from == ValueType::Int) f = static_cast<float>(std::get<int>(in));
    else if (from == ValueType::Float) f = std::get<float>(in);
    else if (from == ValueType::Bool) f = std::get<bool>(in) ? 1.0f : 0.0f;
    else return false;
    return true;
  };
  float f = 0.0f;
  switch (to) {
    case ValueType::Bool:
      if (!num(f)) break;
      out = f != 0.0f;
      return true;
    case ValueType::Int:
      if (!num(f)) break;
      out = static_cast<int>(std::lround(f));
      return true;
    case ValueType::Float:
      if (!num(f)) break;
      out = f;
      return true;
    case ValueType::Vec2:
      if (from == ValueType::Vec3) { out = glm::vec2(std::get<glm::vec3>(in)); return true; }
      if (from == ValueType::Color) { out = glm::vec2(std::get<glm::vec4>(in)); return true; }
      if (num(f)) { out = glm::vec2{f}; return true; }
      break;
    case ValueType::Vec3:
      if (from == ValueType::Vec2) { out = glm::vec3(std::get<glm::vec2>(in), 0.0f); return true; }
      if (from == ValueType::Color) { out = glm::vec3(std::get<glm::vec4>(in)); return true; }
      if (num(f)) { out = glm::vec3{f}; return true; }
      break;
    case ValueType::Color:
      if (from == ValueType::Vec3) { out = glm::vec4(std::get<glm::vec3>(in), 1.0f); return true; }
      break;
    case ValueType::String:
      break;
  }
  out = defaultValue(to);
  return false;
}

PropertyInfo prop(std::string name, Value def, std::string labelJa, std::string group) {
  PropertyInfo p;
  p.name = std::move(name);
  p.type = typeOf(def);
  p.def = std::move(def);
  p.labelJa = std::move(labelJa);
  p.group = std::move(group);
  return p;
}

PropertyInfo rangeProp(std::string name, float def, float min, float max, float step, std::string labelJa,
                       std::string group) {
  PropertyInfo p = prop(std::move(name), def, std::move(labelJa), std::move(group));
  p.hint = Hint::Range;
  p.min = min;
  p.max = max;
  p.step = step;
  return p;
}

PropertyInfo enumProp(std::string name, int def, std::vector<std::string> names, std::string labelJa,
                      std::string group) {
  PropertyInfo p = prop(std::move(name), def, std::move(labelJa), std::move(group));
  p.hint = Hint::Enum;
  p.enumNames = std::move(names);
  return p;
}

PropertyInfo choiceProp(std::string name, std::string def, std::function<std::vector<std::string>()> choices,
                        std::string labelJa, std::string group) {
  PropertyInfo p = prop(std::move(name), std::move(def), std::move(labelJa), std::move(group));
  p.hint = Hint::Choice;
  p.choices = std::move(choices);
  return p;
}

PropertyInfo fileProp(std::string name, std::string filter, std::string labelJa, std::string group) {
  PropertyInfo p = prop(std::move(name), std::string{}, std::move(labelJa), std::move(group));
  p.hint = Hint::File;
  p.filter = std::move(filter);
  return p;
}

ClassDB& ClassDB::instance() {
  static ClassDB db;
  return db;
}

ClassDB::ClassDB() {
  // The core classes. Everything else comes from modules.
  ClassInfo node;
  node.name = "Node";
  node.labelJa = "ノード";
  node.descriptionJa = "いちばん基本のノード。位置を持たない（まとめ役・タイマーなどの土台）";
  node.properties = {prop("editor_description", std::string{}, "メモ", "ノード")};
  node.properties.back().hint = Hint::Multiline;
  classes_.push_back(node);

  ClassInfo n3;
  n3.name = "Node3D";
  n3.parent = "Node";
  n3.labelJa = "3D ノード";
  n3.descriptionJa = "3D 空間の位置・向き・大きさを持つ。子は一緒に動く（3D シーンのまとめ役にも使う）";
  n3.family = Family::Spatial3D;
  n3.properties = {prop("position", glm::vec3{0.0f}, "位置", "Transform"),
                   prop("rotation_degrees", glm::vec3{0.0f}, "回転（度）", "Transform"),
                   prop("scale", glm::vec3{1.0f}, "大きさ", "Transform"),
                   prop("visible", true, "表示する", "表示")};
  classes_.push_back(n3);

  ClassInfo ci;
  ci.name = "CanvasItem";
  ci.parent = "Node";
  ci.labelJa = "2D・UI の土台";
  ci.descriptionJa = "画面に描く物（2D と UI）の共通部分";
  ci.family = Family::Canvas2D;
  ci.canCreate = false;
  ci.properties = {prop("visible", true, "表示する", "表示"), prop("modulate", glm::vec4{1.0f}, "色をかける", "表示"),
                   rangeProp("z_index", 0.0f, -100.0f, 100.0f, 1.0f, "重なり順（大きいほど前）", "表示")};
  ci.properties.back().type = ValueType::Int;
  ci.properties.back().def = 0;
  classes_.push_back(ci);

  ClassInfo n2;
  n2.name = "Node2D";
  n2.parent = "CanvasItem";
  n2.labelJa = "2D ノード";
  n2.descriptionJa = "2D の位置・回転・大きさ（ピクセル）を持つ。子は一緒に動く（2D シーンのまとめ役にも使う）";
  n2.family = Family::Canvas2D;
  n2.properties = {prop("position", glm::vec2{0.0f}, "位置", "Transform"),
                   prop("rotation_degrees", 0.0f, "回転（度）", "Transform"),
                   prop("scale", glm::vec2{1.0f}, "大きさ", "Transform")};
  classes_.push_back(n2);
}

bool ClassDB::registerClass(ClassInfo info) {
  if (info.name.empty()) return false;
  if (info.name != "Node" && !find(info.parent)) return false;
  if (info.family == Family::Other && !info.parent.empty()) info.family = family(info.parent);
  for (ClassInfo& c : classes_) {
    if (c.name == info.name) {
      c = std::move(info);
      return true;
    }
  }
  classes_.push_back(std::move(info));
  return true;
}

bool ClassDB::addProperty(const std::string& cls, PropertyInfo info) {
  for (ClassInfo& c : classes_) {
    if (c.name != cls) continue;
    for (PropertyInfo& p : c.properties) {
      if (p.name == info.name) {
        p = std::move(info);
        return true;
      }
    }
    c.properties.push_back(std::move(info));
    return true;
  }
  return false;
}

const ClassInfo* ClassDB::find(const std::string& name) const {
  for (const ClassInfo& c : classes_)
    if (c.name == name) return &c;
  return nullptr;
}

bool ClassDB::isA(const std::string& cls, const std::string& base) const {
  const ClassInfo* c = find(cls);
  if (!c) return base == "Node";
  for (int guard = 0; c && guard < 64; ++guard) {
    if (c->name == base) return true;
    c = c->parent.empty() ? nullptr : find(c->parent);
  }
  return false;
}

Family ClassDB::family(const std::string& cls) const {
  const ClassInfo* c = find(cls);
  return c ? c->family : Family::Other;
}

std::vector<const PropertyInfo*> ClassDB::properties(const std::string& cls) const {
  std::vector<const ClassInfo*> chain;
  for (const ClassInfo* c = find(cls); c && chain.size() < 64; c = c->parent.empty() ? nullptr : find(c->parent))
    chain.push_back(c);
  if (chain.empty()) chain.push_back(find("Node"));
  std::vector<const PropertyInfo*> out;
  for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
    for (const PropertyInfo& p : (*it)->properties) {
      // a subclass may redefine a property (other default): keep the place, use the newer one
      auto same = std::find_if(out.begin(), out.end(), [&](const PropertyInfo* o) { return o->name == p.name; });
      if (same != out.end()) *same = &p;
      else out.push_back(&p);
    }
  }
  return out;
}

const PropertyInfo* ClassDB::property(const std::string& cls, const std::string& prop) const {
  for (const ClassInfo* c = find(cls); c; c = c->parent.empty() ? nullptr : find(c->parent))
    for (const PropertyInfo& p : c->properties)
      if (p.name == prop) return &p;
  if (!find(cls) && cls != "Node") return property("Node", prop);
  return nullptr;
}

std::vector<const ClassInfo*> ClassDB::classes() const {
  std::vector<const ClassInfo*> out;
  for (const ClassInfo& c : classes_) out.push_back(&c);
  return out;
}

std::vector<const ClassInfo*> ClassDB::children(const std::string& cls) const {
  std::vector<const ClassInfo*> out;
  for (const ClassInfo& c : classes_)
    if (c.parent == cls) out.push_back(&c);
  return out;
}

}  // namespace devibe::nodes
