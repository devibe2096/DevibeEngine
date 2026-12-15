// A material graph: its nodes and wires, reading and writing "*.material.json", and the
// ready-made materials.

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "devibe/material/material.h"

namespace devibe::material {

using json = nlohmann::json;

// ---------------------------------------------------------------- graph

GraphNode* Graph::find(int id) {
  for (GraphNode& n : nodes)
    if (n.id == id) return &n;
  return nullptr;
}

const GraphNode* Graph::find(int id) const {
  for (const GraphNode& n : nodes)
    if (n.id == id) return &n;
  return nullptr;
}

const GraphNode* Graph::output() const {
  for (const GraphNode& n : nodes)
    if (n.type == "Output") return &n;
  return nullptr;
}

GraphNode& Graph::add(const std::string& type, glm::vec2 position) {
  int id = 1;
  for (const GraphNode& n : nodes) id = std::max(id, n.id + 1);
  GraphNode n;
  n.id = id;
  n.type = type;
  n.position = position;
  nodes.push_back(std::move(n));
  return nodes.back();
}

bool Graph::remove(int id) {
  const GraphNode* n = find(id);
  if (!n || n->type == "Output") return false;
  links.erase(std::remove_if(links.begin(), links.end(), [&](const Link& l) { return l.fromNode == id || l.toNode == id; }), links.end());
  nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const GraphNode& x) { return x.id == id; }), nodes.end());
  return true;
}

const Link* Graph::linkTo(int toNode, const std::string& toPin) const {
  for (const Link& l : links)
    if (l.toNode == toNode && l.toPin == toPin) return &l;
  return nullptr;
}

bool Graph::disconnect(int toNode, const std::string& toPin) {
  const auto before = links.size();
  links.erase(std::remove_if(links.begin(), links.end(), [&](const Link& l) { return l.toNode == toNode && l.toPin == toPin; }), links.end());
  return links.size() != before;
}

bool Graph::connect(int fromNode, const std::string& fromPin, int toNode, const std::string& toPin) {
  const GraphNode* from = find(fromNode);
  const GraphNode* to = find(toNode);
  const NodeType* fromType = from ? findNodeType(from->type) : nullptr;
  const NodeType* toType = to ? findNodeType(to->type) : nullptr;
  if (!fromType || !toType || fromNode == toNode) return false;
  const bool hasOut = std::any_of(fromType->outputs.begin(), fromType->outputs.end(), [&](const OutputDef& o) { return o.id == fromPin; });
  const bool hasIn = std::any_of(toType->inputs.begin(), toType->inputs.end(), [&](const InputDef& i) { return i.id == toPin; });
  if (!hasOut || !hasIn) return false;
  // a loop? walk back from `fromNode`: it must not depend on `toNode`
  std::set<int> seen;
  std::vector<int> stack{fromNode};
  while (!stack.empty()) {
    const int id = stack.back();
    stack.pop_back();
    if (id == toNode) return false;
    if (!seen.insert(id).second) continue;
    for (const Link& l : links)
      if (l.toNode == id) stack.push_back(l.fromNode);
  }
  disconnect(toNode, toPin);
  links.push_back({fromNode, fromPin, toNode, toPin});
  return true;
}

glm::vec4 Graph::value(const GraphNode& node, const std::string& id) const {
  if (auto it = node.values.find(id); it != node.values.end()) return it->second;
  if (const NodeType* t = findNodeType(node.type)) {
    for (const FieldDef& f : t->fields)
      if (f.id == id) return f.value;
    for (const InputDef& i : t->inputs)
      if (i.id == id) return i.fallback;
  }
  return glm::vec4{0.0f};
}

std::string Graph::text(const GraphNode& node, const std::string& id) const {
  if (auto it = node.texts.find(id); it != node.texts.end()) return it->second;
  if (const NodeType* t = findNodeType(node.type))
    for (const FieldDef& f : t->fields)
      if (f.id == id) return f.text;
  return {};
}

Graph emptyGraph() {
  Graph g;
  g.add("Output", {520.0f, 160.0f});
  return g;
}

// ---------------------------------------------------------------- files

std::string toJson(const Graph& graph) {
  json root = json::object();
  root["format"] = "devibe-material";
  root["version"] = 1;
  json nodes = json::array();
  for (const GraphNode& n : graph.nodes) {
    json j = json::object();
    j["id"] = n.id;
    j["type"] = n.type;
    j["x"] = n.position.x;
    j["y"] = n.position.y;
    if (!n.values.empty()) {
      json values = json::object();
      for (const auto& [k, v] : n.values) values[k] = json::array({v.x, v.y, v.z, v.w});
      j["values"] = std::move(values);
    }
    if (!n.texts.empty()) {
      json texts = json::object();
      for (const auto& [k, v] : n.texts) texts[k] = v;
      j["texts"] = std::move(texts);
    }
    nodes.push_back(std::move(j));
  }
  root["nodes"] = std::move(nodes);
  json links = json::array();
  for (const Link& l : graph.links) links.push_back(json{{"from", l.fromNode}, {"out", l.fromPin}, {"to", l.toNode}, {"in", l.toPin}});
  root["links"] = std::move(links);
  return root.dump(1, ' ', false, json::error_handler_t::replace);
}

bool fromJson(const std::string& text, Graph& out, std::string* error) {
  auto fail = [&](const char* why) {
    if (error) *error = why;
    return false;
  };
  const json root = json::parse(text, nullptr, false);
  if (root.is_discarded() || !root.is_object()) return fail("JSON として読めません");
  if (root.value("format", std::string{}) != "devibe-material") return fail("マテリアルのファイルではありません（format が devibe-material ではない）");
  Graph g;
  if (root.contains("nodes") && root["nodes"].is_array()) {
    for (const json& j : root["nodes"]) {
      if (!j.is_object() || !j.contains("id") || !j["id"].is_number_integer()) continue;
      GraphNode n;
      n.id = j["id"].get<int>();
      n.type = j.value("type", std::string{});
      if (n.id <= 0 || n.type.empty() || g.find(n.id)) continue;
      n.position = {j.value("x", 0.0f), j.value("y", 0.0f)};
      if (j.contains("values") && j["values"].is_object()) {
        for (const auto& [k, v] : j["values"].items()) {
          glm::vec4 value{0.0f};
          if (v.is_number()) value.x = v.get<float>();
          else if (v.is_array())
            for (std::size_t i = 0; i < v.size() && i < 4; ++i)
              if (v[i].is_number()) value[static_cast<int>(i)] = v[i].get<float>();
          n.values[k] = value;
        }
      }
      if (j.contains("texts") && j["texts"].is_object())
        for (const auto& [k, v] : j["texts"].items())
          if (v.is_string()) n.texts[k] = v.get<std::string>();
      g.nodes.push_back(std::move(n));
    }
  }
  if (!g.output()) g.add("Output", {520.0f, 160.0f});
  if (root.contains("links") && root["links"].is_array()) {
    for (const json& j : root["links"]) {
      if (!j.is_object()) continue;
      // through connect(): wires to pins that are not there, and loops, are left out
      g.connect(j.value("from", 0), j.value("out", std::string{}), j.value("to", 0), j.value("in", std::string{}));
    }
  }
  out = std::move(g);
  return true;
}

bool loadFile(const std::filesystem::path& file, Graph& out, std::string* error) {
  std::ifstream f(file, std::ios::binary);
  if (!f) {
    if (error) *error = "ファイルを開けません";
    return false;
  }
  std::stringstream text;
  text << f.rdbuf();
  return fromJson(text.str(), out, error);
}

bool saveFile(const std::filesystem::path& file, const Graph& graph, std::string* error) {
  std::error_code ec;
  if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
  std::ofstream f(file, std::ios::binary | std::ios::trunc);
  if (!f) {
    if (error) *error = "ファイルに書けません";
    return false;
  }
  f << toJson(graph);
  return static_cast<bool>(f);
}

// ---------------------------------------------------------------- ready-made materials

namespace {

struct TemplateInfo {
  const char* name;
  const char* labelJa;
};
constexpr TemplateInfo kTemplates[] = {{"Basic", "基本（色・金属・粗さ）"}, {"Metal", "金属（金）"},       {"Plastic", "つやのあるプラスチック"}, {"Glow", "光る（点滅）"},
                                       {"Checker", "市松模様"},              {"Rock", "岩（ノイズ）"},      {"Water", "流れる水"},                {"Hologram", "ホログラム"},
                                       {"Dissolve", "溶けて消える"},          {"SpriteFlash", "スプライトを光らせる（2D）"}};

// A small helper to lay nodes out in columns while building a template.
struct Builder {
  Graph g = emptyGraph();
  int out() { return g.output()->id; }
  int add(const char* type, float x, float y) { return g.add(type, {x, y}).id; }
  void set(int node, const char* id, glm::vec4 v) { g.find(node)->values[id] = v; }
  void text(int node, const char* id, const char* v) { g.find(node)->texts[id] = v; }
  void wire(int from, const char* fromPin, int to, const char* toPin) { g.connect(from, fromPin, to, toPin); }
  int color(float x, float y, glm::vec3 c) {
    const int n = add("Constant3", x, y);
    set(n, "value", {c, 0.0f});
    return n;
  }
  int number(float x, float y, float v) {
    const int n = add("Constant", x, y);
    set(n, "value", {v, 0, 0, 0});
    return n;
  }
  int scalarParam(float x, float y, const char* name, float v) {
    const int n = add("ScalarParameter", x, y);
    text(n, "name", name);
    set(n, "value", {v, 0, 0, 0});
    return n;
  }
  int colorParam(float x, float y, const char* name, glm::vec4 c) {
    const int n = add("ColorParameter", x, y);
    text(n, "name", name);
    set(n, "value", c);
    return n;
  }
};

}  // namespace

const char* templateName(Template t) { return t < Template::Count ? kTemplates[static_cast<int>(t)].name : ""; }
const char* templateLabelJa(Template t) { return t < Template::Count ? kTemplates[static_cast<int>(t)].labelJa : ""; }

Template templateFromName(const std::string& name) {
  for (int i = 0; i < static_cast<int>(Template::Count); ++i)
    if (name == kTemplates[i].name) return static_cast<Template>(i);
  return Template::Count;
}

Graph makeTemplate(Template t) {
  Builder b;
  const int o = b.out();
  switch (t) {
    case Template::Basic: {
      b.wire(b.colorParam(180, 60, "Color", {0.85f, 0.35f, 0.25f, 1.0f}), "rgb", o, "baseColor");
      b.wire(b.scalarParam(180, 220, "Metallic", 0.0f), "out", o, "metallic");
      b.wire(b.scalarParam(180, 320, "Roughness", 0.5f), "out", o, "roughness");
      break;
    }
    case Template::Metal: {
      b.wire(b.color(220, 80, {1.0f, 0.77f, 0.34f}), "out", o, "baseColor");
      b.wire(b.number(220, 200, 1.0f), "out", o, "metallic");
      b.wire(b.scalarParam(220, 280, "Roughness", 0.25f), "out", o, "roughness");
      break;
    }
    case Template::Plastic: {
      b.wire(b.colorParam(220, 80, "Color", {0.9f, 0.1f, 0.12f, 1.0f}), "rgb", o, "baseColor");
      b.wire(b.number(220, 240, 0.15f), "out", o, "roughness");
      break;
    }
    case Template::Glow: {
      // a dark body whose light pulses: emissive = color x strength x pulse
      b.wire(b.color(200, 40, {0.05f, 0.05f, 0.06f}), "out", o, "baseColor");
      const int color = b.colorParam(-80, 200, "Glow", {0.2f, 0.8f, 1.0f, 1.0f});
      const int pulse = b.add("Pulse", -80, 380);
      b.set(pulse, "speed", {0.5f, 0, 0, 0});
      const int strength = b.add("Multiply", 80, 380);
      b.wire(pulse, "out", strength, "a");
      b.set(strength, "b", {3.0f, 0, 0, 0});
      const int light = b.add("Multiply", 280, 240);
      b.wire(color, "rgb", light, "a");
      b.wire(strength, "out", light, "b");
      b.wire(light, "out", o, "emissive");
      break;
    }
    case Template::Checker: {
      const int uv = b.add("WorldUV", -200, 120);
      const int checker = b.add("Checker", -20, 120);
      b.set(checker, "count", {1.0f, 0, 0, 0});
      b.wire(uv, "out", checker, "uv");
      const int mix = b.add("Lerp", 220, 80);
      b.wire(b.color(0, 260, {0.15f, 0.15f, 0.17f}), "out", mix, "a");
      b.wire(b.color(0, 360, {0.9f, 0.9f, 0.86f}), "out", mix, "b");
      b.wire(checker, "out", mix, "alpha");
      b.wire(mix, "out", o, "baseColor");
      b.wire(b.number(260, 300, 0.8f), "out", o, "roughness");
      break;
    }
    case Template::Rock: {
      // two sizes of noise in the world: big patches and fine grain
      const int pos = b.add("WorldPosition", -360, 120);
      const int big = b.add("Noise", -160, 60);
      b.set(big, "scale", {1.5f, 0, 0, 0});
      b.wire(pos, "out", big, "a");
      const int fine = b.add("Noise", -160, 200);
      b.set(fine, "scale", {9.0f, 0, 0, 0});
      b.wire(pos, "out", fine, "a");
      const int both = b.add("Lerp", 20, 120);
      b.wire(big, "out", both, "a");
      b.wire(fine, "out", both, "b");
      b.set(both, "alpha", {0.35f, 0, 0, 0});
      const int mix = b.add("Lerp", 240, 80);
      b.wire(b.color(20, 300, {0.25f, 0.23f, 0.22f}), "out", mix, "a");
      b.wire(b.color(20, 400, {0.62f, 0.58f, 0.52f}), "out", mix, "b");
      b.wire(both, "out", mix, "alpha");
      b.wire(mix, "out", o, "baseColor");
      const int rough = b.add("Lerp", 260, 300);
      b.set(rough, "a", {0.95f, 0, 0, 0});
      b.set(rough, "b", {0.6f, 0, 0, 0});
      b.wire(fine, "out", rough, "alpha");
      b.wire(rough, "out", o, "roughness");
      break;
    }
    case Template::Water: {
      // two layers of noise sliding over each other, see-through, brighter where seen at a flat angle
      const int uv = b.add("WorldUV", -520, 140);
      const int flowA = b.add("Panner", -340, 60);
      b.set(flowA, "speed", {0.08f, 0.03f, 0, 0});
      b.wire(uv, "out", flowA, "uv");
      const int flowB = b.add("Panner", -340, 220);
      b.set(flowB, "speed", {-0.05f, 0.06f, 0, 0});
      b.wire(uv, "out", flowB, "uv");
      const int waveA = b.add("Noise", -160, 60);
      b.set(waveA, "scale", {2.0f, 0, 0, 0});
      b.wire(flowA, "out", waveA, "a");
      const int waveB = b.add("Noise", -160, 220);
      b.set(waveB, "scale", {3.5f, 0, 0, 0});
      b.wire(flowB, "out", waveB, "a");
      const int waves = b.add("Multiply", 20, 140);
      b.wire(waveA, "out", waves, "a");
      b.wire(waveB, "out", waves, "b");
      const int mix = b.add("Lerp", 220, 60);
      b.wire(b.colorParam(-20, 300, "Deep", {0.02f, 0.18f, 0.32f, 1.0f}), "rgb", mix, "a");
      b.wire(b.colorParam(-20, 460, "Shallow", {0.25f, 0.75f, 0.85f, 1.0f}), "rgb", mix, "b");
      b.wire(waves, "out", mix, "alpha");
      b.wire(mix, "out", o, "baseColor");
      b.wire(b.number(280, 240, 0.08f), "out", o, "roughness");
      const int rim = b.add("Fresnel", 200, 400);
      b.set(rim, "exponent", {3.0f, 0, 0, 0});
      const int alpha = b.add("Lerp", 380, 380);
      b.set(alpha, "a", {0.55f, 0, 0, 0});
      b.set(alpha, "b", {0.95f, 0, 0, 0});
      b.wire(rim, "out", alpha, "alpha");
      b.wire(alpha, "out", o, "opacity");
      b.set(o, "blend", {2.0f, 0, 0, 0});
      break;
    }
    case Template::Hologram: {
      // no lights, adds its light: lines moving up, brighter at the edges
      const int pos = b.add("WorldPosition", -520, 80);
      const int height = b.add("Mask", -360, 80);
      b.set(height, "x", {0.0f, 0, 0, 0});
      b.set(height, "y", {1.0f, 0, 0, 0});
      b.wire(pos, "out", height, "a");
      const int lines = b.add("Multiply", -200, 80);
      b.wire(height, "out", lines, "a");
      b.set(lines, "b", {12.0f, 0, 0, 0});
      const int time = b.add("Time", -360, 220);
      b.set(time, "speed", {2.0f, 0, 0, 0});
      const int moving = b.add("Subtract", -40, 120);
      b.wire(lines, "out", moving, "a");
      b.wire(time, "out", moving, "b");
      const int saw = b.add("Frac", 120, 120);
      b.wire(moving, "out", saw, "a");
      const int rim = b.add("Fresnel", -40, 300);
      b.set(rim, "exponent", {2.0f, 0, 0, 0});
      b.set(rim, "base", {0.1f, 0, 0, 0});
      const int light = b.add("Add", 280, 200);
      b.wire(saw, "out", light, "a");
      b.wire(rim, "out", light, "b");
      const int colored = b.add("Multiply", 440, 120);
      b.wire(b.colorParam(240, -40, "Color", {0.2f, 0.9f, 1.0f, 1.0f}), "rgb", colored, "a");
      b.wire(light, "out", colored, "b");
      b.wire(colored, "out", o, "emissive");
      b.wire(b.color(440, 20, {0.0f, 0.0f, 0.0f}), "out", o, "baseColor");
      b.wire(light, "out", o, "opacity");
      b.set(o, "blend", {3.0f, 0, 0, 0});
      b.set(o, "shading", {1.0f, 0, 0, 0});
      b.g.find(o)->position = {660.0f, 140.0f};
      break;
    }
    case Template::Dissolve: {
      // holes grow where the noise is under "Amount"; the rim of each hole glows
      const int noise = b.add("Noise", -300, 220);
      b.set(noise, "scale", {6.0f, 0, 0, 0});
      b.wire(b.add("WorldUV", -480, 220), "out", noise, "a");
      const int amount = b.scalarParam(-300, 380, "Amount", 0.45f);
      const int cut = b.add("Step", -80, 260);
      b.wire(amount, "out", cut, "a");
      b.wire(noise, "out", cut, "b");
      b.wire(cut, "out", o, "opacity");
      const int edgeAt = b.add("Add", -80, 420);
      b.wire(amount, "out", edgeAt, "a");
      b.set(edgeAt, "b", {0.08f, 0, 0, 0});
      const int inside = b.add("Step", 100, 420);
      b.wire(edgeAt, "out", inside, "a");
      b.wire(noise, "out", inside, "b");
      const int rim = b.add("OneMinus", 260, 420);
      b.wire(inside, "out", rim, "a");
      const int glow = b.add("Multiply", 400, 340);
      b.wire(b.color(220, 260, {4.0f, 1.4f, 0.2f}), "out", glow, "a");
      b.wire(rim, "out", glow, "b");
      b.wire(glow, "out", o, "emissive");
      b.wire(b.colorParam(220, 40, "Color", {0.55f, 0.6f, 0.7f, 1.0f}), "rgb", o, "baseColor");
      b.set(o, "blend", {1.0f, 0, 0, 0});
      b.set(o, "opacityClip", {0.5f, 0, 0, 0});
      b.g.find(o)->position = {620.0f, 160.0f};
      break;
    }
    case Template::SpriteFlash: {
      // a sprite's own picture, flashing toward white (a character that was hit)
      const int picture = b.add("ItemTexture", -260, 100);
      const int pulse = b.add("Pulse", -260, 300);
      b.set(pulse, "speed", {2.0f, 0, 0, 0});
      const int mix = b.add("Lerp", 100, 100);
      b.wire(picture, "rgb", mix, "a");
      b.wire(b.colorParam(-100, 420, "Flash", {1.0f, 1.0f, 1.0f, 1.0f}), "rgb", mix, "b");
      b.wire(pulse, "out", mix, "alpha");
      b.wire(mix, "out", o, "baseColor");
      b.wire(picture, "a", o, "opacity");
      b.set(o, "blend", {2.0f, 0, 0, 0});
      b.set(o, "shading", {1.0f, 0, 0, 0});
      break;
    }
    case Template::Count: break;
  }
  return b.g;
}

}  // namespace devibe::material
