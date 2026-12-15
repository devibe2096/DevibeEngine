#include "devibe/nodes/node.h"

#include <algorithm>
#include <cctype>

#include <nlohmann/json.hpp>

namespace devibe::nodes {

using json = nlohmann::json;

// ---------------------------------------------------------------- Node

Node* Node::findChild(const std::string& name) const {
  for (const auto& c : children_)
    if (c->name_ == name) return c.get();
  return nullptr;
}

int Node::indexInParent() const {
  if (!parent_) return 0;
  for (std::size_t i = 0; i < parent_->children_.size(); ++i)
    if (parent_->children_[i].get() == this) return static_cast<int>(i);
  return -1;
}

bool Node::isAncestorOf(const Node& other) const {
  for (const Node* p = other.parent_; p; p = p->parent_)
    if (p == this) return true;
  return false;
}

std::string Node::path() const {
  if (!parent_) return name_;
  return parent_->path() + "/" + name_;
}

Value Node::get(const std::string& prop) const {
  auto it = values_.find(prop);
  if (it != values_.end()) return it->second;
  if (const PropertyInfo* p = ClassDB::instance().property(type_, prop)) return p->def;
  return false;
}

namespace {
template <class T>
T as(const Value& v, ValueType t) {
  Value out;
  convertValue(v, t, out);
  return std::get<T>(out);
}
}  // namespace

bool Node::getBool(const std::string& p) const { return as<bool>(get(p), ValueType::Bool); }
int Node::getInt(const std::string& p) const { return as<int>(get(p), ValueType::Int); }
float Node::getFloat(const std::string& p) const { return as<float>(get(p), ValueType::Float); }
glm::vec2 Node::getVec2(const std::string& p) const { return as<glm::vec2>(get(p), ValueType::Vec2); }
glm::vec3 Node::getVec3(const std::string& p) const { return as<glm::vec3>(get(p), ValueType::Vec3); }
glm::vec4 Node::getColor(const std::string& p) const { return as<glm::vec4>(get(p), ValueType::Color); }
std::string Node::getString(const std::string& p) const {
  const Value v = get(p);
  return typeOf(v) == ValueType::String ? std::get<std::string>(v) : std::string{};
}

void Node::set(const std::string& prop, Value v) {
  if (const PropertyInfo* p = ClassDB::instance().property(type_, prop)) {
    Value conv;
    if (!convertValue(v, p->type, conv)) return;  // wrong kind: ignored
    if (p->hint == Hint::Range && p->max > p->min) {
      if (p->type == ValueType::Float) conv = std::clamp(std::get<float>(conv), p->min, p->max);
      if (p->type == ValueType::Int)
        conv = std::clamp(std::get<int>(conv), static_cast<int>(p->min), static_cast<int>(p->max));
    }
    if (p->hint == Hint::Enum && p->type == ValueType::Int && !p->enumNames.empty())
      conv = std::clamp(std::get<int>(conv), 0, static_cast<int>(p->enumNames.size()) - 1);
    auto it = values_.find(prop);
    if (conv == p->def) {
      if (it != values_.end()) {
        values_.erase(it);
        ++revision_;
        if (p->onChanged) p->onChanged(*this);
      }
      return;
    }
    if (it != values_.end() && it->second == conv) return;
    values_[prop] = std::move(conv);
    ++revision_;
    if (p->onChanged) p->onChanged(*this);
    return;
  } else {
    auto it = values_.find(prop);
    if (it != values_.end() && it->second == v) return;
    values_[prop] = std::move(v);
  }
  ++revision_;
}

// ---------------------------------------------------------------- SceneTree

SceneTree::SceneTree() { clear(); }
SceneTree::SceneTree(const std::string& rootType, const std::string& rootName) { clear(rootType, rootName); }

std::unique_ptr<Node> SceneTree::makeNode(const std::string& type, const std::string& name) {
  auto n = std::make_unique<Node>();
  n->id_ = nextId_++;
  n->type_ = type;
  n->name_ = name.empty() ? type : name;
  return n;
}

void SceneTree::index(Node& n) {
  byId_[n.id_] = &n;
  for (auto& c : n.children_) index(*c);
}
void SceneTree::unindex(Node& n) {
  byId_.erase(n.id_);
  for (auto& c : n.children_) unindex(*c);
}

void SceneTree::clear(const std::string& rootType, const std::string& rootName) {
  byId_.clear();
  nextId_ = 1;
  root_ = makeNode(rootType, rootName.empty() ? std::string("Scene") : rootName);
  index(*root_);
  ++structureRevision_;
}

Node* SceneTree::find(NodeId id) const {
  auto it = byId_.find(id);
  return it == byId_.end() ? nullptr : it->second;
}

Node* SceneTree::findByPath(const std::string& path) const {
  std::vector<std::string> parts;
  std::size_t start = 0;
  while (start <= path.size()) {
    const std::size_t slash = path.find('/', start);
    const std::string part = path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
    if (!part.empty()) parts.push_back(part);
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  Node* n = root_.get();
  std::size_t i = 0;
  if (!parts.empty() && parts[0] == root_->name_) i = 1;
  for (; i < parts.size() && n; ++i) n = n->findChild(parts[i]);
  return n;
}

void SceneTree::forEach(const std::function<void(Node&)>& f) const {
  std::vector<Node*> stack{root_.get()};
  while (!stack.empty()) {
    Node* n = stack.back();
    stack.pop_back();
    f(*n);
    for (auto it = n->children_.rbegin(); it != n->children_.rend(); ++it) stack.push_back(it->get());
  }
}

std::vector<Node*> SceneTree::all() const {
  std::vector<Node*> out;
  forEach([&](Node& n) { out.push_back(&n); });
  return out;
}

std::string SceneTree::uniqueChildName(const Node& parent, const std::string& wanted, const Node* except) const {
  std::string base = wanted.empty() ? std::string("Node") : wanted;
  // names cannot contain '/' (it separates the path)
  std::replace(base.begin(), base.end(), '/', '_');
  auto taken = [&](const std::string& n) {
    for (const auto& c : parent.children_)
      if (c.get() != except && c->name_ == n) return true;
    return false;
  };
  if (!taken(base)) return base;
  // "Cube3" -> stem "Cube", start counting from 2 like Godot
  std::size_t digits = base.size();
  while (digits > 0 && std::isdigit(static_cast<unsigned char>(base[digits - 1]))) --digits;
  const std::string stem = digits > 0 ? base.substr(0, digits) : base;
  for (int i = 2;; ++i) {
    const std::string candidate = stem + std::to_string(i);
    if (!taken(candidate)) return candidate;
  }
}

Node* SceneTree::create(const std::string& type, Node* parent, const std::string& name, int index) {
  if (!ClassDB::instance().exists(type)) return nullptr;
  if (!parent) parent = root_.get();
  if (!find(parent->id_)) return nullptr;
  auto n = makeNode(type, {});
  n->name_ = uniqueChildName(*parent, name.empty() ? type : name);
  n->parent_ = parent;
  Node* raw = n.get();
  const std::size_t at = index < 0 ? parent->children_.size()
                                   : std::min<std::size_t>(static_cast<std::size_t>(index), parent->children_.size());
  parent->children_.insert(parent->children_.begin() + static_cast<std::ptrdiff_t>(at), std::move(n));
  this->index(*raw);
  ++structureRevision_;
  return raw;
}

bool SceneTree::remove(NodeId id) {
  Node* n = find(id);
  if (!n || !n->parent_) return false;
  Node* parent = n->parent_;
  const int i = n->indexInParent();
  unindex(*n);
  parent->children_.erase(parent->children_.begin() + i);
  ++structureRevision_;
  return true;
}

bool SceneTree::reparent(NodeId id, NodeId newParent, int index) {
  Node* n = find(id);
  Node* p = find(newParent);
  if (!n || !p || !n->parent_ || n == p || n->isAncestorOf(*p)) return false;
  Node* old = n->parent_;
  const int i = n->indexInParent();
  std::unique_ptr<Node> owned = std::move(old->children_[static_cast<std::size_t>(i)]);
  old->children_.erase(old->children_.begin() + i);
  owned->name_ = uniqueChildName(*p, owned->name_);
  owned->parent_ = p;
  const std::size_t at = index < 0 ? p->children_.size()
                                   : std::min<std::size_t>(static_cast<std::size_t>(index), p->children_.size());
  p->children_.insert(p->children_.begin() + static_cast<std::ptrdiff_t>(at), std::move(owned));
  ++structureRevision_;
  return true;
}

bool SceneTree::moveTo(NodeId id, int index) {
  Node* n = find(id);
  if (!n || !n->parent_) return false;
  auto& list = n->parent_->children_;
  const int from = n->indexInParent();
  const int to = std::clamp(index, 0, static_cast<int>(list.size()) - 1);
  if (from == to) return true;
  std::unique_ptr<Node> owned = std::move(list[static_cast<std::size_t>(from)]);
  list.erase(list.begin() + from);
  list.insert(list.begin() + to, std::move(owned));
  ++structureRevision_;
  return true;
}

bool SceneTree::rename(NodeId id, const std::string& name) {
  Node* n = find(id);
  if (!n || name.empty()) return false;
  n->name_ = n->parent_ ? uniqueChildName(*n->parent_, name, n) : name;
  ++structureRevision_;
  return true;
}

bool SceneTree::changeType(NodeId id, const std::string& type) {
  Node* n = find(id);
  if (!n || !ClassDB::instance().exists(type)) return false;
  n->type_ = type;
  // drop values the new class does not know and that came from the old class
  for (auto it = n->values_.begin(); it != n->values_.end();) {
    if (!ClassDB::instance().property(type, it->first)) it = n->values_.erase(it);
    else ++it;
  }
  ++n->revision_;
  ++structureRevision_;
  return true;
}

// ---------------------------------------------------------------- JSON

namespace {

json valueToJson(const Value& v) {
  switch (typeOf(v)) {
    case ValueType::Bool: return std::get<bool>(v);
    case ValueType::Int: return std::get<int>(v);
    case ValueType::Float: return std::get<float>(v);
    case ValueType::String: return std::get<std::string>(v);
    case ValueType::Vec2: { auto a = std::get<glm::vec2>(v); return json::array({a.x, a.y}); }
    case ValueType::Vec3: { auto a = std::get<glm::vec3>(v); return json::array({a.x, a.y, a.z}); }
    case ValueType::Color: { auto a = std::get<glm::vec4>(v); return json::array({a.x, a.y, a.z, a.w}); }
  }
  return nullptr;
}

// Reads a value: the property's kind when the class knows it, else guessed from the JSON.
bool valueFromJson(const json& j, const PropertyInfo* p, Value& out) {
  auto arr = [&](std::size_t n, float* f) {
    if (!j.is_array() || j.size() != n) return false;
    for (std::size_t i = 0; i < n; ++i) {
      if (!j[i].is_number()) return false;
      f[i] = j[i].get<float>();
    }
    return true;
  };
  float f[4] = {};
  if (p) {
    switch (p->type) {
      case ValueType::Bool: if (!j.is_boolean()) return false; out = j.get<bool>(); return true;
      case ValueType::Int: if (!j.is_number()) return false; out = static_cast<int>(j.get<double>()); return true;
      case ValueType::Float: if (!j.is_number()) return false; out = j.get<float>(); return true;
      case ValueType::String: if (!j.is_string()) return false; out = j.get<std::string>(); return true;
      case ValueType::Vec2: if (!arr(2, f)) return false; out = glm::vec2{f[0], f[1]}; return true;
      case ValueType::Vec3: if (!arr(3, f)) return false; out = glm::vec3{f[0], f[1], f[2]}; return true;
      case ValueType::Color: if (!arr(4, f)) return false; out = glm::vec4{f[0], f[1], f[2], f[3]}; return true;
    }
    return false;
  }
  if (j.is_boolean()) out = j.get<bool>();
  else if (j.is_number_integer()) out = j.get<int>();
  else if (j.is_number()) out = j.get<float>();
  else if (j.is_string()) out = j.get<std::string>();
  else if (arr(2, f)) out = glm::vec2{f[0], f[1]};
  else if (arr(3, f)) out = glm::vec3{f[0], f[1], f[2]};
  else if (arr(4, f)) out = glm::vec4{f[0], f[1], f[2], f[3]};
  else return false;
  return true;
}

}  // namespace

struct TreeJson {
  static json write(const Node& n, bool withIds) {
    json j;
    if (withIds) j["id"] = n.id_;
    j["type"] = n.type_;
    j["name"] = n.name_;
    if (!n.values_.empty()) {
      json props = json::object();
      for (const auto& [k, v] : n.values_) props[k] = valueToJson(v);
      j["props"] = std::move(props);
    }
    if (!n.payload.empty()) {
      json data = json::parse(n.payload, nullptr, false);
      if (!data.is_discarded()) j["data"] = std::move(data);
    }
    if (!n.children_.empty()) {
      json kids = json::array();
      for (const auto& c : n.children_) kids.push_back(write(*c, withIds));
      j["children"] = std::move(kids);
    }
    return j;
  }

  // keepIds: use the saved ids (whole tree); otherwise give new ones (paste).
  static std::unique_ptr<Node> read(SceneTree& tree, const json& j, bool keepIds, int depth) {
    if (depth > 256 || !j.is_object()) return nullptr;
    auto n = std::make_unique<Node>();
    n->type_ = j.value("type", std::string("Node"));
    n->name_ = j.value("name", n->type_);
    if (n->name_.empty()) n->name_ = n->type_;
    NodeId id = keepIds && j.contains("id") && j["id"].is_number_unsigned() ? j["id"].get<NodeId>() : kNoNode;
    if (id == kNoNode || tree.byId_.count(id)) id = tree.nextId_++;
    else tree.nextId_ = std::max(tree.nextId_, id + 1);
    n->id_ = id;
    tree.byId_[id] = n.get();  // reserve now so ids stay unique while reading
    if (j.contains("props") && j["props"].is_object()) {
      for (const auto& [k, v] : j["props"].items()) {
        Value val;
        if (valueFromJson(v, ClassDB::instance().property(n->type_, k), val)) n->values_[k] = std::move(val);
      }
    }
    if (j.contains("data") && j["data"].is_object()) n->payload = j["data"].dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    if (j.contains("children") && j["children"].is_array()) {
      for (const json& cj : j["children"]) {
        auto c = read(tree, cj, keepIds, depth + 1);
        if (!c) continue;
        c->parent_ = n.get();
        c->name_ = tree.uniqueChildName(*n, c->name_);
        n->children_.push_back(std::move(c));
      }
    }
    return n;
  }
};

std::string SceneTree::toJson() const {
  json j;
  j["format"] = "devibe-nodes";
  j["version"] = 1;
  j["root"] = TreeJson::write(*root_, true);
  return j.dump(1, ' ', false, nlohmann::json::error_handler_t::replace);
}

bool SceneTree::fromJson(const std::string& text, std::string* error) {
  auto fail = [&](const char* msg) {
    if (error) *error = msg;
    return false;
  };
  const json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return fail("JSON として読めません");
  if (j.value("format", "") != "devibe-nodes") return fail("ノードの木のデータではありません");
  if (!j.contains("root") || !j["root"].is_object()) return fail("root がありません");
  SceneTree fresh;
  fresh.byId_.clear();
  fresh.nextId_ = 1;
  fresh.root_.reset();
  auto root = TreeJson::read(fresh, j["root"], true, 0);
  if (!root) return fail("root が読めません");
  byId_.clear();
  nextId_ = fresh.nextId_;
  root_ = std::move(root);
  index(*root_);
  ++structureRevision_;
  return true;
}

std::string SceneTree::branchToJson(NodeId id) const {
  const Node* n = find(id);
  if (!n) return {};
  json j;
  j["format"] = "devibe-branch";
  j["node"] = TreeJson::write(*n, false);
  return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

Node* SceneTree::pasteBranch(const std::string& text, Node* parent, int index) {
  const json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || j.value("format", "") != "devibe-branch" || !j.contains("node")) return nullptr;
  if (!parent) parent = root_.get();
  if (!find(parent->id_)) return nullptr;
  auto n = TreeJson::read(*this, j["node"], false, 0);
  if (!n) return nullptr;
  n->parent_ = parent;
  n->name_ = uniqueChildName(*parent, n->name_);
  Node* raw = n.get();
  const std::size_t at = index < 0 ? parent->children_.size()
                                   : std::min<std::size_t>(static_cast<std::size_t>(index), parent->children_.size());
  parent->children_.insert(parent->children_.begin() + static_cast<std::ptrdiff_t>(at), std::move(n));
  this->index(*raw);
  ++structureRevision_;
  return raw;
}

Node* SceneTree::duplicate(NodeId id) {
  Node* n = find(id);
  if (!n || !n->parent_) return nullptr;
  return pasteBranch(branchToJson(id), n->parent_, n->indexInParent() + 1);
}

// ---------------------------------------------------------------- history

void TreeHistory::reset(std::string current) {
  current_ = std::move(current);
  undo_.clear();
  redo_.clear();
}

void TreeHistory::commit(std::string current) {
  if (current == current_) return;
  undo_.push_back(std::move(current_));
  if (undo_.size() > kMaxSteps) undo_.erase(undo_.begin());
  current_ = std::move(current);
  redo_.clear();
}

const std::string& TreeHistory::undo() {
  if (!undo_.empty()) {
    redo_.push_back(std::move(current_));
    current_ = std::move(undo_.back());
    undo_.pop_back();
  }
  return current_;
}

const std::string& TreeHistory::redo() {
  if (!redo_.empty()) {
    undo_.push_back(std::move(current_));
    current_ = std::move(redo_.back());
    redo_.pop_back();
  }
  return current_;
}

}  // namespace devibe::nodes
