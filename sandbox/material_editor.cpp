// Editor screens of the material module:
//
//   the material editor   a window after Unreal's Material Editor. Left: the material on a ball
//                         (or a box / a floor) and the values of the selected node. Middle: the
//                         graph - nodes with pins, wires between them, ending in the output node.
//                         Right: every kind of node, to click into the graph.
//                         What is changed shows at once, here and on everything in the scene that
//                         uses the material.
//   the inspector         for a node that can have a material: make one, pick one, edit it.
//   the console           "material ..." commands, so materials can be made and checked without a window.
//
// No icons are used: words and colors only (a pin's color says what kind of value it carries).

#include "module_editors.h"

#if DEVIBE_MODULE_MATERIAL

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

#include "devibe/ui/theme.h"

namespace sandbox_modules::detail {

using namespace devibe;
namespace mt = devibe::material;
namespace fs = std::filesystem;

namespace {

const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

std::string toUtf8(const fs::path& p) {
  const std::u8string s = p.generic_u8string();
  return std::string(s.begin(), s.end());
}
fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

constexpr const char* kUnsavedKey = "<new material>";  // what the library calls a material that has no file yet

// Everything the material editor remembers.
struct EditState {
  std::string path;  // the file inside the project ("materials/gold.material.json"); empty: no file yet
  mt::Graph graph = mt::emptyGraph();
  mt::Compiled compiled;
  std::string saved;        // the graph as it was last saved or loaded (JSON)
  std::string shaderError;  // what the graphics card said, if it refused the shader
  std::vector<std::string> undo, redo;
  bool needCompile = true;
  bool wanted = false;  // bring the window to the front
  // the view on the graph
  glm::vec2 scroll{0.0f};  // the graph point at the view's top left
  float zoom = 1.0f;
  bool fit = true;
  std::set<int> selected;
  // what the mouse is doing
  enum class Drag { None, Pan, Nodes, Box, Wire } drag = Drag::None;
  glm::vec2 dragStart{0.0f};  // graph point where it began
  bool dragMoved = false;
  std::string beforeDrag;  // the graph before nodes were moved (one undo step when they really moved)
  std::map<int, glm::vec2> dragFrom;
  int wireNode = 0;
  std::string wirePin;
  bool wireFromOutput = true;
  glm::vec2 menuAt{0.0f};  // where a node made from the menu goes
  bool menuWire = false;   // the menu was opened by letting a wire go: the new node is wired to it
  int menuNode = 0;        // the node the context menu is about
  char search[64] = {};
  // the preview
  render::PreviewHandle preview;
  int previewPixels = 0;
  int shape = 0;  // 0 ball, 1 box, 2 floor
  float yaw = 0.7f, pitch = 0.35f;
  char newName[64] = "NewMaterial";
  float listAge = 1e9f;
  std::vector<std::string> pictures, materials;  // files of the project, for picking
};

EditState& state() {
  static EditState s;
  return s;
}

std::string keyOf(const EditState& s) { return s.path.empty() ? std::string(kUnsavedKey) : s.path; }

bool isChanged(const EditState& s) { return mt::toJson(s.graph) != s.saved; }

// Call before a change of the graph: one undo step.
void beginChange(EditState& s) {
  s.undo.push_back(mt::toJson(s.graph));
  if (s.undo.size() > 100) s.undo.erase(s.undo.begin());
  s.redo.clear();
  s.needCompile = true;
}

void stepBack(EditState& s, std::vector<std::string>& from, std::vector<std::string>& to) {
  if (from.empty()) return;
  to.push_back(mt::toJson(s.graph));
  mt::Graph g;
  if (mt::fromJson(from.back(), g)) s.graph = std::move(g);
  from.pop_back();
  s.selected.clear();
  s.needCompile = true;
}

void recompile(EditState& s) {
  s.needCompile = false;
  s.compiled = mt::compile(s.graph);
  s.shaderError.clear();
  MaterialContext& c = materialContext();
  if (s.compiled.ok && c.library) {
    std::string error;
    if (!c.library->show(keyOf(s), s.graph, &error)) s.shaderError = error;
  }
}

void setGraph(EditState& s, const std::string& path, mt::Graph graph) {
  s.path = path;
  s.graph = std::move(graph);
  s.saved = mt::toJson(s.graph);
  s.undo.clear();
  s.redo.clear();
  s.selected.clear();
  s.needCompile = true;
  s.fit = true;
  s.drag = EditState::Drag::None;
}

bool loadInto(EditState& s, const std::string& path, std::string* error) {
  MaterialContext& c = materialContext();
  if (!c.library) return false;
  mt::Graph g;
  if (!mt::loadFile(c.library->projectDir() / fromUtf8(path), g, error)) return false;
  setGraph(s, path, std::move(g));
  return true;
}

// "materials/<name>.material.json", with a number added when that file is there already.
std::string freeMaterialPath(const std::string& wanted) {
  MaterialContext& c = materialContext();
  std::string name;
  for (char ch : wanted) name += (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') ? '_' : ch;
  if (name.empty()) name = "Material";
  const fs::path dir = c.library ? c.library->projectDir() : fs::path{};
  for (int i = 1;; ++i) {
    const std::string candidate = "materials/" + name + (i > 1 ? std::to_string(i) : std::string{}) + mt::kFileExtension;
    std::error_code ec;
    if (!fs::exists(dir / fromUtf8(candidate), ec)) return candidate;
  }
}

bool saveGraph(EditState& s, std::string* error) {
  MaterialContext& c = materialContext();
  if (!c.library) return false;
  if (s.path.empty()) s.path = freeMaterialPath(s.newName);
  if (!mt::saveFile(c.library->projectDir() / fromUtf8(s.path), s.graph, error)) return false;
  s.saved = mt::toJson(s.graph);
  c.library->forget(s.path);  // (what the file says and what is shown are the same again)
  s.needCompile = true;
  s.listAge = 1e9f;
  return true;
}

void refreshLists(EditState& s, float dt) {
  s.listAge += dt;
  if (s.listAge < 3.0f) return;
  s.listAge = 0.0f;
  s.pictures.clear();
  s.materials.clear();
  MaterialContext& c = materialContext();
  if (!c.library) return;
  const fs::path root = c.library->projectDir();
  std::error_code ec;
  for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
    if (it.depth() == 0 && it->is_directory(ec)) {
      const std::string top = toUtf8(it->path().filename());
      if (top == "exports" || (!top.empty() && top[0] == '.')) {
        it.disable_recursion_pending();
        continue;
      }
    }
    if (!it->is_regular_file(ec)) continue;
    std::string name = toUtf8(fs::relative(it->path(), root, ec));
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    auto ends = [&](const char* suffix) {
      const std::string x = suffix;
      return lower.size() >= x.size() && lower.compare(lower.size() - x.size(), x.size(), x) == 0;
    };
    if (ends(mt::kFileExtension)) s.materials.push_back(name);
    else if (ends(".png") || ends(".jpg") || ends(".jpeg") || ends(".bmp") || ends(".tga")) s.pictures.push_back(name);
  }
  std::sort(s.pictures.begin(), s.pictures.end());
  std::sort(s.materials.begin(), s.materials.end());
}

// ---------------------------------------------------------------- how nodes look

ImVec4 categoryColor(const std::string& category) {
  const ui::Palette& p = ui::palette();
  if (category == "output") return ImVec4{0.42f, 0.36f, 0.24f, 1.0f};
  if (category == "constant") return ui::withAlpha(p.accentGreen, 1.0f);
  if (category == "parameter") return p.accentBlue;
  if (category == "input") return p.accentRed;
  if (category == "texture") return p.accentPurple;
  if (category == "vector") return p.accentYellow;
  if (category == "pattern") return p.accentOrange;
  return p.accentGray;
}

// A pin's color says what goes through it, like in Unreal: a number is green, vectors are yellow tones.
ImU32 typeColor(render::MatType t) {
  switch (t) {
    case render::MatType::Float: return IM_COL32(150, 235, 130, 255);
    case render::MatType::Vec2: return IM_COL32(240, 200, 110, 255);
    case render::MatType::Vec3: return IM_COL32(250, 225, 70, 255);
    case render::MatType::Vec4: return IM_COL32(250, 150, 190, 255);
  }
  return IM_COL32(200, 200, 200, 255);
}

ImU32 kindColor(mt::PinKind k) {
  switch (k) {
    case mt::PinKind::Float: return typeColor(render::MatType::Float);
    case mt::PinKind::Vec2: return typeColor(render::MatType::Vec2);
    case mt::PinKind::Vec3: return typeColor(render::MatType::Vec3);
    case mt::PinKind::Vec4: return typeColor(render::MatType::Vec4);
    case mt::PinKind::Any: break;
  }
  return IM_COL32(190, 190, 190, 255);
}

// Where a node and its pins are on the screen.
struct NodeBox {
  ImVec2 min, max;
  float titleH = 0.0f, rowH = 0.0f;
  std::vector<ImVec2> inputs, outputs;  // pin centers
};

std::string valueText(const mt::Graph& g, const mt::GraphNode& n, const mt::NodeType& t) {
  char buf[96] = {};
  if (t.id == "Constant" || t.id == "ScalarParameter") {
    std::snprintf(buf, sizeof(buf), "%.3g", static_cast<double>(g.value(n, "value").x));
  } else if (t.id == "Constant2") {
    const glm::vec4 v = g.value(n, "value");
    std::snprintf(buf, sizeof(buf), "%.3g, %.3g", static_cast<double>(v.x), static_cast<double>(v.y));
  } else if (t.id == "TextureSample") {
    const std::string file = g.text(n, "file");
    return file.empty() ? std::string("—") : toUtf8(fromUtf8(file).filename());
  }
  std::string out = buf;
  if (t.id == "ScalarParameter" || t.id == "ColorParameter") out = g.text(n, "name") + (out.empty() ? "" : " = " + out);
  return out;
}

bool showsColor(const mt::NodeType& t) { return t.id == "Constant3" || t.id == "Constant4" || t.id == "ColorParameter"; }

}  // namespace

// ---------------------------------------------------------------- shared with modules.cpp

void materialEditorShow(const std::string& path) {
  EditState& s = state();
  s.wanted = true;
  if (path.empty()) {
    setGraph(s, {}, mt::makeTemplate(mt::Template::Basic));
    return;
  }
  if (path == s.path) return;
  std::string error;
  if (!loadInto(s, path, &error)) std::fprintf(stderr, "[Material] %s: %s\n", path.c_str(), error.c_str());
}

bool materialEditorTakeWanted() {
  EditState& s = state();
  const bool w = s.wanted;
  s.wanted = false;
  return w;
}

std::string materialCreateFile(const std::string& templateId, const std::string& name, std::string* error) {
  MaterialContext& c = materialContext();
  if (!c.library) {
    if (error) *error = "マテリアルの準備ができていません";
    return {};
  }
  const mt::Template t = mt::templateFromName(templateId);
  if (t == mt::Template::Count) {
    if (error) *error = "そのテンプレートはありません: " + templateId;
    return {};
  }
  const std::string path = freeMaterialPath(name.empty() ? templateId : name);
  if (!mt::saveFile(c.library->projectDir() / fromUtf8(path), mt::makeTemplate(t), error)) return {};
  state().listAge = 1e9f;
  return path;
}

// ---------------------------------------------------------------- GPU against CPU

namespace {

// A graph that sends one node's result (made of the UV, spread over negative and positive
// numbers) to the base color, so every kind of calculation can be compared pixel by pixel.
mt::Graph probeGraph(const std::string& type) {
  mt::Graph g = mt::emptyGraph();
  const int out = g.output()->id;
  const mt::NodeType* t = mt::findNodeType(type);
  // a = uv * (3.1, 2.3) - 1.07 ; b = position.xy * 1.47 + 0.23
  // (numbers that are not round, so no pixel sits exactly on the edge of a step or a remainder)
  const int uv = g.add("TexCoord").id;
  g.find(uv)->values["tiling"] = {3.1f, 2.3f, 0, 0};
  const int a = g.add("Subtract").id;
  g.connect(uv, "out", a, "a");
  g.find(a)->values["b"] = {1.07f, 0, 0, 0};
  const int pos = g.add("WorldPosition").id;
  const int xy = g.add("Mask").id;
  g.connect(pos, "out", xy, "a");
  const int scaled = g.add("Multiply").id;
  g.connect(xy, "out", scaled, "a");
  g.find(scaled)->values["b"] = {1.47f, 0, 0, 0};
  const int b = g.add("Add").id;
  g.connect(scaled, "out", b, "a");
  g.find(b)->values["b"] = {0.23f, 0, 0, 0};
  const int node = g.add(type).id;
  int wired = 0;
  for (const mt::InputDef& in : t->inputs) {
    if (in.kind == mt::PinKind::Vec3) {  // (Cross) a 3D value: the 2D one with a number after it
      const int three = g.add("Append").id;
      g.connect(wired % 2 == 0 ? a : b, "out", three, "a");
      g.find(three)->values["b"] = {0.5f + 0.25f * static_cast<float>(wired), 0, 0, 0};
      g.connect(three, "out", node, in.id);
    } else if (in.kind == mt::PinKind::Float) {
      const int one = g.add("Mask").id;  // a single number: the x of a or b
      g.find(one)->values["y"] = glm::vec4{0.0f};
      g.connect(wired % 2 == 0 ? a : b, "out", one, "a");
      g.connect(one, "out", node, in.id);
    } else {
      g.connect(wired % 2 == 0 ? a : b, "out", node, in.id);
    }
    ++wired;
  }
  // whatever comes out (1 to 4 numbers) becomes a color
  const mt::Compiled c = mt::compile(g);
  const std::string first = t->outputs.empty() ? std::string{} : t->outputs.front().id;
  render::MatType kind = render::MatType::Float;
  if (auto it = c.pinTypes.find(mt::outputKey(node, first)); it != c.pinTypes.end()) kind = it->second;
  if (!c.pinTypes.count(mt::outputKey(node, first))) {
    // (not reached yet: wire it once to learn its kind)
    mt::Graph probe = g;
    probe.connect(node, first, out, "opacity");
    const mt::Compiled pc = mt::compile(probe);
    if (auto it = pc.pinTypes.find(mt::outputKey(node, first)); it != pc.pinTypes.end()) kind = it->second;
  }
  if (kind == render::MatType::Vec2) {
    const int three = g.add("Append").id;
    g.connect(node, first, three, "a");
    g.find(three)->values["b"] = {0.3f, 0, 0, 0};
    g.connect(three, "out", out, "baseColor");
  } else {
    g.connect(node, first, out, "baseColor");
  }
  return g;
}

}  // namespace

std::string materialSelfCheck() {
  MaterialContext& c = materialContext();
  if (!c.renderer) return "マテリアルの準備ができていません";
  render::Renderer& r = *c.renderer;
  // a square of 2 x 2 m facing the camera, seen straight on without perspective
  static render::MeshHandle quad;
  if (!quad.valid()) {
    const render::Vertex v[4] = {{{-1, -1, 0}, {0, 0}, {0, 0, 1}}, {{1, -1, 0}, {1, 0}, {0, 0, 1}}, {{1, 1, 0}, {1, 1}, {0, 0, 1}}, {{-1, 1, 0}, {0, 1}, {0, 0, 1}}};
    const std::uint32_t i[6] = {0, 1, 2, 0, 2, 3};
    quad = r.createMesh(v, i);
  }
  constexpr int kSize = 24;
  const render::PreviewHandle target = r.createPreview(kSize, kSize);
  if (!target.valid()) return "画面の外に描く場所を作れませんでした";
  const glm::vec3 eye{0.0f, 0.0f, 5.0f};
  const glm::vec4 clear{0.25f, 0.5f, 0.75f, 1.0f};
  const float time = 1.37f;
  r.setTime(time);

  std::vector<std::pair<std::string, mt::Graph>> graphs;
  for (int i = 0; i < static_cast<int>(mt::Template::Count); ++i)
    graphs.emplace_back(std::string("template ") + mt::templateName(static_cast<mt::Template>(i)), mt::makeTemplate(static_cast<mt::Template>(i)));
  for (const mt::NodeType& t : mt::nodeTypes()) {
    if (t.id == "Output" || t.id == "TextureSample") continue;  // (pictures from files are filtered by the card; not compared)
    graphs.emplace_back("node " + t.id, probeGraph(t.id));
  }

  std::string problem;
  for (const auto& [name, graph] : graphs) {
    const mt::Compiled compiled = mt::compile(graph);
    if (!compiled.ok) {
      problem = name + ": 組み立てられません";
      for (const mt::Issue& i : compiled.issues)
        if (i.error) problem += "（" + i.textJa + "）";
      break;
    }
    std::string error;
    const std::vector<render::TextureHandle> none(compiled.program.textures.size());
    const render::MaterialHandle material = r.createMaterial(compiled.program, none, &error);
    if (!material.valid()) {
      problem = name + ": シェーダーを作れません: " + error;
      break;
    }
    render::DrawItem item;
    item.mesh = quad;
    item.graph = material;
    render::PreviewScene scene;
    scene.viewProjection = glm::ortho(-1.0f, 1.0f, -1.0f, 1.0f, 0.1f, 10.0f) * glm::lookAt(eye, glm::vec3{0.0f}, glm::vec3{0.0f, 1.0f, 0.0f});
    scene.eye = eye;
    scene.clearColor = clear;
    scene.items = std::span<const render::DrawItem>(&item, 1);
    scene.unlit = true;
    r.drawPreview(target, scene);
    const std::vector<std::uint8_t> pixels = r.readPreview(target);
    r.destroyMaterial(material);
    if (pixels.size() != static_cast<std::size_t>(kSize) * kSize * 4) {
      problem = name + ": 絵を読み戻せません";
      break;
    }
    int wrong = 0;
    std::string firstWrong;
    for (int py = 0; py < kSize; ++py) {
      for (int px = 0; px < kSize; ++px) {
        const float x = -1.0f + (static_cast<float>(px) + 0.5f) * 2.0f / kSize, y = 1.0f - (static_cast<float>(py) + 0.5f) * 2.0f / kSize;
        render::MatInputs in;
        in.uv = {x * 0.5f + 0.5f, y * 0.5f + 0.5f};
        in.worldPosition = in.localPosition = {x, y, 0.0f};
        in.normal = {0.0f, 0.0f, 1.0f};
        in.viewDirection = glm::normalize(eye - in.worldPosition);
        in.time = time;
        const render::MatSurface s = render::evaluateMaterial(compiled.program, in);
        glm::vec3 want = s.baseColor + s.emissive;
        switch (compiled.program.blend) {
          case render::MatBlend::Opaque: break;
          case render::MatBlend::Masked:
            if (s.opacity < compiled.program.opacityClip) want = glm::vec3(clear);
            break;
          case render::MatBlend::Translucent: want = glm::mix(glm::vec3(clear), want, s.opacity); break;
          case render::MatBlend::Additive: want = glm::vec3(clear) + want * s.opacity; break;
        }
        want = glm::clamp(want, glm::vec3{0.0f}, glm::vec3{1.0f});
        const std::uint8_t* p = &pixels[(static_cast<std::size_t>(py) * kSize + px) * 4];
        const glm::vec3 got{p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f};
        if (glm::any(glm::greaterThan(glm::abs(got - want), glm::vec3{0.025f}))) {
          if (wrong++ == 0) {
            char text[200];
            std::snprintf(text, sizeof(text), "点 (%d, %d): GPU %.3f %.3f %.3f / CPU %.3f %.3f %.3f", px, py, static_cast<double>(got.r), static_cast<double>(got.g),
                          static_cast<double>(got.b), static_cast<double>(want.r), static_cast<double>(want.g), static_cast<double>(want.b));
            firstWrong = text;
          }
        }
      }
    }
    if (wrong > kSize * kSize * 3 / 100) {  // (a few points right on an edge of a pattern may fall on the other side)
      problem = name + ": GPU と CPU の結果が違います（" + std::to_string(wrong) + " 点）。" + firstWrong;
      break;
    }
  }
  r.destroyPreview(target);
  r.setTime(c.time);
  return problem;
}

// ---------------------------------------------------------------- the console

ConsoleResult materialConsole(nodes::SceneTree& tree, const std::vector<std::string>& a) {
  ConsoleResult r;
  EditState& s = state();
  MaterialContext& c = materialContext();
  auto fail = [&](const std::string& why) {
    r.ok = false;
    r.lines.push_back(why);
    return r;
  };
  auto say = [&](const std::string& text) { r.lines.push_back(text); };
  if (!c.library) return fail("マテリアルの準備ができていません");
  const bool expect = a[0] == "expect";
  const std::size_t base = expect ? 2 : 1;
  const std::string sub = a.size() > base ? a[base] : std::string{};
  auto fileOf = [&](const std::string& path) { return c.library->projectDir() / fromUtf8(path); };
  auto loadGraph = [&](const std::string& path, mt::Graph& g, std::string& error) { return mt::loadFile(fileOf(path), g, &error); };
  // Changes a material file: load, change, save, and show the result everywhere at once.
  auto edit = [&](const std::string& path, const std::function<std::string(mt::Graph&)>& change) -> std::string {
    mt::Graph g;
    std::string error;
    if (!loadGraph(path, g, error)) return "読めません: " + path + "（" + error + "）";
    if (const std::string why = change(g); !why.empty()) return why;
    if (!mt::saveFile(fileOf(path), g, &error)) return "書けません: " + path + "（" + error + "）";
    c.library->forget(path);
    if (s.path == path) setGraph(s, path, g);
    return {};
  };

  if (expect) {
    // expect material パス ok|error / params N / nodes N
    if (a.size() < 4) return fail("使い方: expect material パス ok|error / params N / nodes N");
    mt::Graph g;
    std::string error;
    const bool loaded = loadGraph(a[2], g, error);
    const mt::Compiled compiled = loaded ? mt::compile(g) : mt::Compiled{};
    const std::string& what = a[3];
    if (what == "ok" || what == "error") {
      const bool ok = loaded && compiled.ok && c.library->handle(a[2]).valid();
      if (ok != (what == "ok")) {
        std::string why = loaded ? c.library->errorOf(a[2]) : error;
        for (const mt::Issue& i : compiled.issues)
          if (i.error) why += " " + i.textJa;
        return fail(a[2] + (ok ? " は使えます（エラーのはず）" : " は使えません: " + why));
      }
      say("OK: " + a[2] + (ok ? " は使える" : " は使えない（エラーあり）"));
      return r;
    }
    if (!loaded) return fail("読めません: " + a[2]);
    if ((what == "params" || what == "nodes") && a.size() >= 5) {
      const int have = what == "params" ? static_cast<int>(compiled.program.params.size()) : static_cast<int>(g.nodes.size());
      if (have != std::atoi(a[4].c_str())) return fail(a[2] + " の" + (what == "params" ? "パラメーター" : "ノード") + "は " + std::to_string(have) + " 個（期待 " + a[4] + "）");
      say("OK: " + std::to_string(have) + " 個");
      return r;
    }
    return fail("使い方: expect material パス ok|error / params N / nodes N");
  }

  if (sub.empty()) {  // the project's materials
    refreshLists(s, 1e9f);
    for (const std::string& m : s.materials) {
      mt::Graph g;
      std::string error;
      const bool loaded = loadGraph(m, g, error);
      const mt::Compiled compiled = loaded ? mt::compile(g) : mt::Compiled{};
      say(m + (loaded ? "  ノード " + std::to_string(g.nodes.size()) + (compiled.ok ? "  OK" : "  エラーあり") : "  読めません"));
    }
    if (s.materials.empty()) say("マテリアルはまだありません（material new テンプレート 名前 で作れます）");
    return r;
  }
  if (sub == "templates") {
    for (const MaterialTemplate& t : materialTemplates()) say(t.id + "  " + t.labelJa);
    return r;
  }
  if (sub == "check") {
    const std::string problem = materialSelfCheck();
    if (!problem.empty()) return fail(problem);
    say("OK: GPU の計算は CPU の計算と同じ結果でした（テンプレートと全部のノード）");
    return r;
  }
  if (sub == "new") {  // material new テンプレート [名前]
    if (a.size() < 3) return fail("使い方: material new テンプレート [名前]（テンプレートは material templates）");
    std::string error;
    const std::string path = materialCreateFile(a[2], a.size() >= 4 ? a[3] : std::string{}, &error);
    if (path.empty()) return fail("作れませんでした: " + error);
    say("作りました: " + path);
    return r;
  }
  if (sub == "open") {  // material open パス: show it in the material editor
    if (a.size() < 3) return fail("使い方: material open パス");
    std::string error;
    if (!loadInto(s, a[2], &error)) return fail("開けません: " + a[2] + "（" + error + "）");
    s.wanted = true;
    say("マテリアルエディターで開きました: " + a[2]);
    return r;
  }
  if (sub == "info") {
    if (a.size() < 3) return fail("使い方: material info パス");
    mt::Graph g;
    std::string error;
    if (!loadGraph(a[2], g, error)) return fail("読めません: " + a[2] + "（" + error + "）");
    const mt::Compiled compiled = mt::compile(g);
    say(a[2] + "  ノード " + std::to_string(g.nodes.size()) + "  線 " + std::to_string(g.links.size()) + "  手順 " + std::to_string(compiled.program.code.size()) +
        "  パラメーター " + std::to_string(compiled.program.params.size()) + "  絵 " + std::to_string(compiled.program.textures.size()));
    for (const mt::GraphNode& n : g.nodes) {
      const mt::NodeType* t = mt::findNodeType(n.type);
      std::string line = "  " + std::to_string(n.id) + "  " + n.type + (t ? "（" + t->labelJa + "）" : "（知らない種類）");
      for (const auto& [k, v] : n.values) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "  %s=%.4g %.4g %.4g %.4g", k.c_str(), static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z), static_cast<double>(v.w));
        line += buf;
      }
      for (const auto& [k, v] : n.texts) line += "  " + k + "=\"" + v + "\"";
      say(line);
    }
    for (const mt::Link& l : g.links) say("  線 " + std::to_string(l.fromNode) + "." + l.fromPin + " → " + std::to_string(l.toNode) + "." + l.toPin);
    for (const mt::Issue& i : compiled.issues) say(std::string(i.error ? "  エラー" : "  ヒント") + "（ノード " + std::to_string(i.node) + "）: " + i.textJa);
    return r;
  }
  if (sub == "add") {  // material add パス 種類: a new node (prints its number)
    if (a.size() < 4) return fail("使い方: material add パス 種類");
    if (!mt::findNodeType(a[3]) || a[3] == "Output") return fail("その種類のノードはありません: " + a[3]);
    int id = 0;
    const std::string why = edit(a[2], [&](mt::Graph& g) {
      const mt::GraphNode* output = g.output();
      id = g.add(a[3], output ? output->position + glm::vec2{-260.0f - 40.0f * static_cast<float>(g.nodes.size()), 40.0f * static_cast<float>(g.nodes.size() % 6)} : glm::vec2{0.0f}).id;
      return std::string{};
    });
    if (!why.empty()) return fail(why);
    say("ノードを足しました: " + std::to_string(id) + "（" + a[3] + "）");
    return r;
  }
  if (sub == "connect") {  // material connect パス 元ノード 元ピン 先ノード 先ピン
    if (a.size() < 7) return fail("使い方: material connect パス 元のノード番号 出力ピン 先のノード番号 入力ピン（先は out で出力ノード）");
    const std::string why = edit(a[2], [&](mt::Graph& g) {
      const int to = a[5] == "out" && g.output() ? g.output()->id : std::atoi(a[5].c_str());
      return g.connect(std::atoi(a[3].c_str()), a[4], to, a[6]) ? std::string{} : std::string("つなげません（ノードかピンがない、または輪になる）");
    });
    if (!why.empty()) return fail(why);
    say("つなぎました");
    return r;
  }
  if (sub == "value" || sub == "text") {  // material value パス ノード 名前 数... / material text パス ノード 名前 文字
    if (a.size() < 6) return fail(sub == "value" ? "使い方: material value パス ノード番号 名前 数...（ノードは out で出力ノード）" : "使い方: material text パス ノード番号 名前 文字");
    const std::string why = edit(a[2], [&](mt::Graph& g) {
      mt::GraphNode* n = a[3] == "out" && g.output() ? g.find(g.output()->id) : g.find(std::atoi(a[3].c_str()));
      if (!n) return std::string("そのノードはありません: ") + a[3];
      if (sub == "text") {
        n->texts[a[4]] = a[5];
        return std::string{};
      }
      glm::vec4 v{0.0f};
      for (std::size_t i = 5; i < a.size() && i < 9; ++i) v[static_cast<int>(i - 5)] = std::strtof(a[i].c_str(), nullptr);
      n->values[a[4]] = v;
      return std::string{};
    });
    if (!why.empty()) return fail(why);
    say("変えました");
    return r;
  }
  (void)tree;
  return fail("知らない material のコマンドです: " + sub + "（templates new open info add connect value text check）");
}

// ---------------------------------------------------------------- the inspector

bool materialInspector(nodes::Node& node, EditorHost& host) {
  if (!nodes::ClassDB::instance().property(node.type(), "material")) return false;
  const bool ja = host.ja;
  EditState& s = state();
  MaterialContext& c = materialContext();
  if (!c.library) return false;
  if (!ui::collapsingHeader(T(ja, "マテリアル（材質）", "Material"), ImGuiTreeNodeFlags_DefaultOpen)) return false;
  refreshLists(s, ImGui::GetIO().DeltaTime);
  bool done = false;
  const std::string current = node.getString("material");
  // pick one of the project's materials
  ImGui::SetNextItemWidth(-FLT_MIN);
  if (ImGui::BeginCombo("##pick", current.empty() ? T(ja, "（なし: いつもの見た目）", "(none)") : current.c_str())) {
    if (ImGui::Selectable(T(ja, "（なし: いつもの見た目）", "(none)"), current.empty())) {
      node.set("material", std::string{});
      done = true;
    }
    for (const std::string& m : s.materials) {
      if (ImGui::Selectable(m.c_str(), m == current)) {
        node.set("material", m);
        done = true;
      }
    }
    ImGui::EndCombo();
  }
  if (!current.empty()) {
    if (const std::string error = c.library->errorOf(current); !error.empty()) ImGui::TextColored(ui::palette().error, "%s", error.c_str());
    if (ui::primaryButton(T(ja, "マテリアルエディターで開く", "Open in the material editor"), ImVec2{-FLT_MIN, 0.0f})) materialEditorShow(current);
  }
  // make a new one from a ready-made material
  if (ImGui::Button(T(ja, "新しく作って付ける…", "New material..."), ImVec2{-FLT_MIN, 0.0f})) ImGui::OpenPopup("##newmaterial");
  if (ImGui::BeginPopup("##newmaterial")) {
    ImGui::TextDisabled("%s", T(ja, "名前（materials フォルダーに入ります）", "Name (goes into the materials folder)"));
    ImGui::SetNextItemWidth(240.0f);
    ImGui::InputText("##name", s.newName, sizeof(s.newName));
    ImGui::Separator();
    ImGui::TextDisabled("%s", T(ja, "元にする出来合いの材質", "Start from"));
    for (const MaterialTemplate& t : materialTemplates()) {
      if (!ImGui::Selectable((ja ? t.labelJa : t.id).c_str())) continue;
      std::string error;
      const std::string path = materialCreateFile(t.id, s.newName, &error);
      if (path.empty()) {
        if (host.status) host.status("マテリアルを作れませんでした: " + error);
      } else {
        node.set("material", path);
        done = true;
        materialEditorShow(path);
        if (host.status) host.status(path + " を作って付けました");
      }
    }
    ImGui::EndPopup();
  }
  return done;
}

// ---------------------------------------------------------------- the window

namespace {

// The preview: the material on a shape, lit like a small studio. Drawn off screen every frame.
void drawPreview(EditState& s, bool ja, float width) {
  MaterialContext& c = materialContext();
  const ui::Palette& p = ui::palette();
  const int pixels = static_cast<int>(width) * 2;  // twice the shown size: smoother edges
  if (c.renderer && (!s.preview.valid() || s.previewPixels != pixels)) {
    if (s.preview.valid()) c.renderer->destroyPreview(s.preview);
    s.preview = c.renderer->createPreview(pixels, pixels);
    s.previewPixels = pixels;
  }
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##preview", {width, width});
  if (ImGui::IsItemActive()) {  // drag: look around it
    s.yaw -= ImGui::GetIO().MouseDelta.x * 0.01f;
    s.pitch = std::clamp(s.pitch + ImGui::GetIO().MouseDelta.y * 0.01f, -1.3f, 1.3f);
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "ドラッグで回して見る", "Drag to look around"));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(at, {at.x + width, at.y + width}, ui::toU32(p.recessed), 4.0f);
  if (!c.renderer || !c.library || !s.preview.valid()) return;
  const render::MaterialHandle material = c.library->handle(keyOf(s));
  render::DrawItem item;
  item.mesh = s.shape == 0 ? c.meshes.sphere : s.shape == 1 ? c.meshes.cube : c.meshes.plane;
  item.graph = material;
  item.lit = true;
  // the shapes stand on the ground (0..1 high); the floor is a flat square of 2 m
  if (s.shape == 2) item.model = glm::scale(glm::mat4{1.0f}, glm::vec3{2.0f, 1.0f, 2.0f});
  const glm::vec3 target = s.shape == 2 ? glm::vec3{0.0f} : glm::vec3{0.0f, 0.5f, 0.0f};
  const float distance = s.shape == 2 ? 3.4f : 2.5f;
  const float pitch = s.shape == 2 ? std::max(s.pitch, 0.25f) : s.pitch;
  const glm::vec3 eye = target + glm::vec3{std::sin(s.yaw) * std::cos(pitch), std::sin(pitch), std::cos(s.yaw) * std::cos(pitch)} * distance;
  // a floor under the ball / box, so see-through and shiny materials have something to show against
  std::vector<render::DrawItem> items;
  if (s.shape != 2 && c.meshes.plane.valid() && c.meshes.floor.valid()) {
    render::DrawItem floor;
    floor.mesh = c.meshes.plane;
    floor.texture = c.meshes.floor;
    floor.model = glm::scale(glm::mat4{1.0f}, glm::vec3{8.0f, 1.0f, 8.0f});
    floor.tint = glm::vec4{0.55f, 0.57f, 0.62f, 1.0f};
    floor.lit = true;
    items.push_back(floor);
  }
  render::PreviewScene scene;
  scene.viewProjection = glm::perspective(glm::radians(35.0f), 1.0f, 0.1f, 50.0f) * glm::lookAt(eye, target, glm::vec3{0.0f, 1.0f, 0.0f});
  scene.eye = eye;
  scene.clearColor = glm::vec4{0.16f, 0.18f, 0.22f, 1.0f};
  scene.lights.sunDirection = glm::normalize(glm::vec3{0.5f, 0.8f, 0.45f});
  scene.lights.sunColor = glm::vec3{1.6f};
  scene.lights.skyColor = glm::vec3{0.75f, 0.85f, 1.0f};
  scene.lights.groundColor = glm::vec3{0.35f, 0.32f, 0.3f};
  render::LocalLight rim;  // a second, bluish light from behind, so the dark side has a shape
  rim.position = target + glm::vec3{-2.2f, 1.2f, -2.4f};
  rim.color = glm::vec3{0.5f, 0.6f, 0.9f};
  rim.range = 9.0f;
  scene.lights.locals.push_back(rim);
  if (material.valid()) items.push_back(item);
  scene.items = items;
  c.renderer->drawPreview(s.preview, scene);
  dl->AddImageRounded(ImTextureRef(static_cast<ImTextureID>(c.renderer->previewTextureId(s.preview))), at, {at.x + width, at.y + width}, {0, 1}, {1, 0},
                      IM_COL32(255, 255, 255, 255), 4.0f);
  if (!material.valid())
    dl->AddText({at.x + 10.0f, at.y + 10.0f}, ui::toU32(p.error), T(ja, "まだ表示できません（下のエラーを見てください）", "Not shown yet (see the errors below)"));
}

// One value of a node (a field, or an input nothing is wired to), in the details panel.
// Returns true while the value is being changed. `started` is set when a change begins.
bool editVector(const char* id, glm::vec4& v, int count, bool color, float step, float min, float max, bool& started) {
  bool changed = false;
  if (color && count >= 3) {
    const ImGuiColorEditFlags flags = ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR | (count == 4 ? ImGuiColorEditFlags_AlphaBar : 0);
    changed = count == 4 ? ImGui::ColorEdit4(id, glm::value_ptr(v), flags) : ImGui::ColorEdit3(id, glm::value_ptr(v), flags);
  } else {
    changed = ImGui::DragScalarN(id, ImGuiDataType_Float, glm::value_ptr(v), count, step > 0.0f ? step : 0.01f, max > min ? &min : nullptr, max > min ? &max : nullptr, "%.3g");
  }
  started = ImGui::IsItemActivated();
  return changed;
}

void drawDetails(EditState& s, bool ja) {
  const ui::Palette& p = ui::palette();
  mt::GraphNode* n = s.selected.size() == 1 ? s.graph.find(*s.selected.begin()) : nullptr;
  if (!n && s.graph.output()) n = s.graph.find(s.graph.output()->id);  // nothing selected: the material's own settings
  const mt::NodeType* t = n ? mt::findNodeType(n->type) : nullptr;
  if (!n || !t) return;
  ui::sectionLabel((ja ? t->labelJa : t->labelEn).c_str());
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextDisabled("%s", t->noteJa.c_str());
  ImGui::PopTextWrapPos();
  ImGui::Spacing();
  // Sets a value; one equal to the default is not kept (the file stays small).
  auto store = [&](const std::string& id, glm::vec4 v, glm::vec4 def) {
    if (v == def) n->values.erase(id);
    else n->values[id] = v;
    s.needCompile = true;
  };
  ImGui::PushItemWidth(-FLT_MIN);
  for (const mt::FieldDef& f : t->fields) {
    ImGui::PushID(f.id.c_str());
    ImGui::TextUnformatted((ja ? f.labelJa : f.labelEn).c_str());
    glm::vec4 v = s.graph.value(*n, f.id);
    bool started = false;
    switch (f.kind) {
      case mt::FieldKind::Float:
        if (editVector("##v", v, 1, false, f.step, f.min, f.max, started)) store(f.id, v, f.value);
        break;
      case mt::FieldKind::Vec2:
        if (editVector("##v", v, 2, false, f.step, f.min, f.max, started)) store(f.id, v, f.value);
        break;
      case mt::FieldKind::Vec3:
        if (editVector("##v", v, 3, false, f.step, f.min, f.max, started)) store(f.id, v, f.value);
        break;
      case mt::FieldKind::Color3:
        if (editVector("##v", v, 3, true, 0.0f, 0.0f, 0.0f, started)) store(f.id, v, f.value);
        break;
      case mt::FieldKind::Color4:
        if (editVector("##v", v, 4, true, 0.0f, 0.0f, 0.0f, started)) store(f.id, v, f.value);
        break;
      case mt::FieldKind::Bool: {
        bool on = v.x >= 0.5f;
        if (ImGui::Checkbox("##v", &on)) {
          beginChange(s);
          store(f.id, glm::vec4{on ? 1.0f : 0.0f, 0, 0, 0}, f.value);
        }
        break;
      }
      case mt::FieldKind::Choice: {
        const std::vector<std::string>& names = ja ? f.choicesJa : f.choicesEn;
        const int now = std::clamp(static_cast<int>(std::lround(v.x)), 0, std::max(0, static_cast<int>(names.size()) - 1));
        if (ImGui::BeginCombo("##v", names.empty() ? "" : names[static_cast<std::size_t>(now)].c_str())) {
          for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            if (!ImGui::Selectable(names[static_cast<std::size_t>(i)].c_str(), i == now) || i == now) continue;
            beginChange(s);
            store(f.id, glm::vec4{static_cast<float>(i), 0, 0, 0}, f.value);
          }
          ImGui::EndCombo();
        }
        break;
      }
      case mt::FieldKind::Text:
      case mt::FieldKind::File: {
        char buf[260];
        std::snprintf(buf, sizeof(buf), "%s", s.graph.text(*n, f.id).c_str());
        if (ImGui::InputText("##v", buf, sizeof(buf))) {
          n->texts[f.id] = buf;
          s.needCompile = true;
        }
        started = ImGui::IsItemActivated();
        if (f.kind == mt::FieldKind::File) {
          if (ImGui::BeginCombo("##pick", T(ja, "プロジェクトの絵から選ぶ", "Pick a picture of the project"))) {
            for (const std::string& file : s.pictures) {
              if (!ImGui::Selectable(file.c_str(), file == s.graph.text(*n, f.id))) continue;
              beginChange(s);
              n->texts[f.id] = file;
            }
            if (s.pictures.empty()) ImGui::TextDisabled("%s", T(ja, "（images フォルダーに絵がありません）", "(no pictures in the images folder)"));
            ImGui::EndCombo();
          }
        }
        break;
      }
    }
    if (started) {  // a drag or typing began: the state before it is one undo step
      s.undo.push_back(mt::toJson(s.graph));
      s.redo.clear();
    }
    ImGui::PopID();
  }
  // inputs nothing is wired to: their own values
  for (const mt::InputDef& in : t->inputs) {
    if (!in.editable) continue;
    const bool wired = s.graph.linkTo(n->id, in.id) != nullptr;
    ImGui::PushID(in.id.c_str());
    ImGui::TextUnformatted((ja ? in.labelJa : in.labelEn).c_str());
    if (wired) {
      ImGui::SameLine();
      ImGui::TextColored(p.foregroundDim, "%s", T(ja, "（線がつながっています）", "(wired)"));
    } else {
      glm::vec4 v = s.graph.value(*n, in.id);
      bool started = false;
      const int count = in.kind == mt::PinKind::Vec2 ? 2 : in.kind == mt::PinKind::Vec3 ? 3 : in.kind == mt::PinKind::Vec4 ? 4 : 1;
      const bool isColor = in.id == "baseColor" || in.id == "emissive";
      const bool unit = t->id == "Output" && count == 1;  // metallic, roughness ...: 0..1
      if (editVector("##v", v, count, isColor, 0.01f, unit ? 0.0f : 0.0f, unit ? 1.0f : 0.0f, started)) store(in.id, v, in.fallback);
      if (started) {
        s.undo.push_back(mt::toJson(s.graph));
        s.redo.clear();
      }
    }
    ImGui::PopID();
  }
  ImGui::PopItemWidth();
}

}  // namespace

void materialEditorWindow(EditorHost& host, bool* open) {
  const bool ja = host.ja;
  const ui::Palette& p = ui::palette();
  EditState& s = state();
  MaterialContext& ctx = materialContext();
  const ImGuiIO& io = ImGui::GetIO();
  if (s.needCompile) recompile(s);
  refreshLists(s, io.DeltaTime);

  ImGui::SetNextWindowSize(ImVec2{1180.0f, 720.0f}, ImGuiCond_FirstUseEver);
  const bool changedNow = isChanged(s);
  const std::string title = std::string(T(ja, "マテリアル", "Material")) + " — " + (s.path.empty() ? std::string(T(ja, "（まだ保存していない）", "(not saved yet)")) : s.path) +
                            (changedNow ? " *" : "") + "###material";
  if (!ImGui::Begin(title.c_str(), open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    ImGui::End();
    return;
  }
  const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
  if (focused) takeKeyboard();  // Delete, Ctrl+Z ... are for the graph while this window is in front
  bool wantSave = false, wantFit = false, wantDelete = false, wantDuplicate = false, wantUndo = false, wantRedo = false;
  if (focused && !io.WantTextInput) {
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) wantSave = true;
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z, true)) (io.KeyShift ? wantRedo : wantUndo) = true;
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y, true)) wantRedo = true;
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) wantDuplicate = true;
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) wantDelete = true;
    if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)) wantFit = true;
  }

  // ---------------------------------------------------------------- toolbar
  if (changedNow ? ui::primaryButton(T(ja, "保存", "Save")) : ImGui::Button(T(ja, "保存", "Save"))) wantSave = true;
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "マテリアルをファイルに保存（Ctrl+S）。変えたことは、保存しなくてもすぐ見た目に出ます", "Save the material to its file (Ctrl+S)"));
  ImGui::SameLine();
  if (ImGui::Button(T(ja, "新しく作る", "New"))) ImGui::OpenPopup("##new");
  if (ImGui::BeginPopup("##new")) {
    ImGui::TextDisabled("%s", T(ja, "名前（materials フォルダーに入ります）", "Name (goes into the materials folder)"));
    ImGui::SetNextItemWidth(240.0f);
    ImGui::InputText("##name", s.newName, sizeof(s.newName));
    ImGui::Separator();
    ImGui::TextDisabled("%s", T(ja, "元にする出来合いの材質", "Start from"));
    for (const MaterialTemplate& t : materialTemplates()) {
      if (!ImGui::Selectable((ja ? t.labelJa : t.id).c_str())) continue;
      std::string error;
      const std::string path = materialCreateFile(t.id, s.newName, &error);
      if (path.empty()) {
        if (host.status) host.status("マテリアルを作れませんでした: " + error);
      } else if (loadInto(s, path, &error)) {
        if (host.status) host.status(path + " を作りました");
      }
    }
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(220.0f);
  if (ImGui::BeginCombo("##open", T(ja, "ほかのマテリアルを開く", "Open another material"))) {
    for (const std::string& m : s.materials) {
      if (!ImGui::Selectable(m.c_str(), m == s.path) || m == s.path) continue;
      std::string error;
      if (!loadInto(s, m, &error) && host.status) host.status("開けません: " + m + "（" + error + "）");
    }
    if (s.materials.empty()) ImGui::TextDisabled("%s", T(ja, "（まだありません）", "(none yet)"));
    ImGui::EndCombo();
  }
  ui::toolbarSeparator();
  ImGui::BeginDisabled(s.undo.empty());
  if (ImGui::Button(T(ja, "元に戻す", "Undo"))) wantUndo = true;
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, 2.0f);
  ImGui::BeginDisabled(s.redo.empty());
  if (ImGui::Button(T(ja, "やり直す", "Redo"))) wantRedo = true;
  ImGui::EndDisabled();
  ui::toolbarSeparator();
  if (ImGui::Button(T(ja, "全体を見る", "Show all"))) wantFit = true;
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(ja, "ノード全部が見えるようにする（F）", "Fit every node into the view (F)"));
  // put the material on the node selected in the scene
  nodes::Node* target = host.tree ? host.tree->find(host.selected) : nullptr;
  const bool canApply = target && !s.path.empty() && nodes::ClassDB::instance().property(target->type(), "material") != nullptr;
  ui::toolbarSeparator();
  ImGui::BeginDisabled(!canApply);
  if (ImGui::Button(T(ja, "選んでいるノードに付ける", "Put on the selected node")) && canApply) {
    target->set("material", s.path);
    if (host.commit) host.commit();
    if (host.status) host.status(target->name() + " に " + s.path + " を付けました");
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s", s.path.empty() ? T(ja, "先に保存してください（ファイルになったマテリアルを付けられます）", "Save first")
                                           : T(ja, "シーンで選んでいる形・2D・UI のノードに、このマテリアルを付ける", "Give this material to the node selected in the scene"));
  // how it stands
  ImGui::SameLine(0.0f, 16.0f);
  int errors = 0;
  for (const mt::Issue& i : s.compiled.issues) errors += i.error ? 1 : 0;
  if (errors > 0 || !s.shaderError.empty()) {
    ImGui::TextColored(p.error, T(ja, "エラー %d 件（下に出ています）", "%d errors (below)"), errors + (s.shaderError.empty() ? 0 : 1));
  } else {
    ImGui::TextColored(p.success, "OK");
    ImGui::SameLine();
    if (ja) ui::textDim("手順 %d ・ パラメーター %d ・ 絵 %d", static_cast<int>(s.compiled.program.code.size()), static_cast<int>(s.compiled.program.params.size()),
                        static_cast<int>(s.compiled.program.textures.size()));
    else ui::textDim("%d steps, %d parameters, %d textures", static_cast<int>(s.compiled.program.code.size()), static_cast<int>(s.compiled.program.params.size()),
                     static_cast<int>(s.compiled.program.textures.size()));
  }

  // ---------------------------------------------------------------- left: preview and the selected node
  const float leftW = 270.0f, rightW = 200.0f;
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const float issuesH = (s.compiled.issues.empty() && s.shaderError.empty()) ? 0.0f : std::min(110.0f, 26.0f + 20.0f * static_cast<float>(s.compiled.issues.size() + 1));
  const float bodyH = std::max(120.0f, avail.y - issuesH);
  ImGui::BeginChild("##left", {leftW, bodyH}, ImGuiChildFlags_None);
  drawPreview(s, ja, leftW - 10.0f);
  static const char* const kShapesJa[] = {"球", "箱", "床"};
  static const char* const kShapesEn[] = {"Ball", "Box", "Floor"};
  for (int i = 0; i < 3; ++i) {
    if (i > 0) ImGui::SameLine(0.0f, 2.0f);
    if (ui::toggleButton(ja ? kShapesJa[i] : kShapesEn[i], s.shape == i)) s.shape = i;
  }
  ImGui::Separator();
  ImGui::BeginChild("##details", {0.0f, 0.0f}, ImGuiChildFlags_None);
  drawDetails(s, ja);
  ImGui::EndChild();
  ImGui::EndChild();
  ImGui::SameLine();

  // ---------------------------------------------------------------- middle: the graph
  const float canvasW = std::max(160.0f, avail.x - leftW - rightW - ImGui::GetStyle().ItemSpacing.x * 2.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0f, 0.0f});
  ImGui::PushStyleColor(ImGuiCol_ChildBg, p.recessed);
  ImGui::BeginChild("##graph", {canvasW, bodyH}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMove);
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const ImVec2 size = ImGui::GetContentRegionAvail();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImGui::InvisibleButton("##canvas", {std::max(size.x, 1.0f), std::max(size.y, 1.0f)},
                         ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
  const bool hovered = ImGui::IsItemHovered();
  ImGui::SetWindowFontScale(s.zoom);
  const float z = s.zoom;
  auto toScreen = [&](glm::vec2 g) { return ImVec2{origin.x + (g.x - s.scroll.x) * z, origin.y + (g.y - s.scroll.y) * z}; };
  auto toGraph = [&](ImVec2 px) { return glm::vec2{(px.x - origin.x) / z + s.scroll.x, (px.y - origin.y) / z + s.scroll.y}; };

  // where every node is
  const float pad = 8.0f * z, pinR = 5.0f * z;
  const float rowH = ImGui::GetTextLineHeight() + 6.0f * z, titleH = ImGui::GetTextLineHeight() + 8.0f * z;
  std::map<int, NodeBox> boxes;
  for (const mt::GraphNode& n : s.graph.nodes) {
    const mt::NodeType* t = mt::findNodeType(n.type);
    NodeBox b;
    b.titleH = titleH;
    b.rowH = rowH;
    float inW = 0.0f, outW = 0.0f;
    const std::string nodeTitle = t ? (ja ? t->labelJa : t->labelEn) : n.type;
    if (t) {
      for (const mt::InputDef& in : t->inputs) inW = std::max(inW, ImGui::CalcTextSize((ja ? in.labelJa : in.labelEn).c_str()).x);
      for (const mt::OutputDef& o : t->outputs) outW = std::max(outW, ImGui::CalcTextSize((ja ? o.labelJa : o.labelEn).c_str()).x);
    }
    const std::string value = t ? valueText(s.graph, n, *t) : std::string{};
    const bool swatch = t && showsColor(*t);
    const float extra = (value.empty() ? 0.0f : rowH) + (swatch ? rowH : 0.0f);
    const std::size_t rows = t ? std::max(t->inputs.size(), t->outputs.size()) : 0;
    const float width = std::max({ImGui::CalcTextSize(nodeTitle.c_str()).x + pad * 2.0f, inW + outW + pad * 4.0f + pinR * 2.0f, ImGui::CalcTextSize(value.c_str()).x + pad * 2.0f, 110.0f * z});
    b.min = toScreen(n.position);
    b.max = {b.min.x + width, b.min.y + titleH + static_cast<float>(rows) * rowH + extra + pad * 0.5f};
    if (t) {
      for (std::size_t i = 0; i < t->inputs.size(); ++i) b.inputs.push_back({b.min.x, b.min.y + titleH + (static_cast<float>(i) + 0.5f) * rowH});
      for (std::size_t i = 0; i < t->outputs.size(); ++i) b.outputs.push_back({b.max.x, b.min.y + titleH + (static_cast<float>(i) + 0.5f) * rowH});
    }
    boxes[n.id] = b;
  }
  auto pinPos = [&](int node, const std::string& pin, bool output) -> ImVec2 {
    const mt::GraphNode* n = s.graph.find(node);
    const mt::NodeType* t = n ? mt::findNodeType(n->type) : nullptr;
    auto it = boxes.find(node);
    if (!t || it == boxes.end()) return origin;
    if (output) {
      for (std::size_t i = 0; i < t->outputs.size(); ++i)
        if (t->outputs[i].id == pin) return it->second.outputs[i];
    } else {
      for (std::size_t i = 0; i < t->inputs.size(); ++i)
        if (t->inputs[i].id == pin) return it->second.inputs[i];
    }
    return it->second.min;
  };

  if (s.fit || wantFit) {  // every node in view
    s.fit = false;
    glm::vec2 lo{1e9f}, hi{-1e9f};
    for (const mt::GraphNode& n : s.graph.nodes) {
      const NodeBox& b = boxes[n.id];
      lo = glm::min(lo, n.position);
      hi = glm::max(hi, n.position + glm::vec2{(b.max.x - b.min.x) / z, (b.max.y - b.min.y) / z});
    }
    if (lo.x <= hi.x && size.x > 40.0f && size.y > 40.0f) {
      const glm::vec2 need = hi - lo + glm::vec2{80.0f};
      s.zoom = std::clamp(std::min(size.x / need.x, size.y / need.y), 0.35f, 1.0f);
      s.scroll = (lo + hi) * 0.5f - glm::vec2{size.x, size.y} * 0.5f / s.zoom;
    }
  }

  // what is under the mouse: a pin, a node, or nothing
  struct Hit {
    int node = 0;
    std::string pin;
    bool output = false;
    bool onPin = false;
  } hit;
  if (hovered) {
    for (auto it = s.graph.nodes.rbegin(); it != s.graph.nodes.rend() && hit.node == 0; ++it) {
      const mt::NodeType* t = mt::findNodeType(it->type);
      const NodeBox& b = boxes[it->id];
      auto nearPin = [&](ImVec2 c) { return std::abs(io.MousePos.x - c.x) <= pinR * 2.2f && std::abs(io.MousePos.y - c.y) <= rowH * 0.5f; };
      if (t) {
        for (std::size_t i = 0; i < b.outputs.size() && !hit.onPin; ++i)
          if (nearPin(b.outputs[i])) hit = {it->id, t->outputs[i].id, true, true};
        for (std::size_t i = 0; i < b.inputs.size() && !hit.onPin; ++i)
          if (nearPin(b.inputs[i])) hit = {it->id, t->inputs[i].id, false, true};
      }
      if (!hit.onPin && io.MousePos.x >= b.min.x && io.MousePos.x <= b.max.x && io.MousePos.y >= b.min.y && io.MousePos.y <= b.max.y) hit.node = it->id;
    }
  }
  const glm::vec2 mouseGraph = toGraph(io.MousePos);

  // ---- the mouse
  using Drag = EditState::Drag;
  bool openMenu = false, openNodeMenu = false;
  if (hovered && io.MouseWheel != 0.0f) {  // zoom around the mouse
    const float before = s.zoom;
    s.zoom = std::clamp(s.zoom * std::pow(1.12f, io.MouseWheel), 0.35f, 1.75f);
    s.scroll = mouseGraph - (mouseGraph - s.scroll) * (before / s.zoom);
  }
  if (hovered && s.drag == Drag::None) {
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      s.dragStart = mouseGraph;
      s.dragMoved = false;
      if (hit.onPin) {
        const mt::Link* existing = hit.output ? nullptr : s.graph.linkTo(hit.node, hit.pin);
        if (existing) {  // pulling a wire off an input: it comes along, to be put elsewhere or dropped
          const mt::Link was = *existing;
          beginChange(s);
          s.graph.disconnect(hit.node, hit.pin);
          s.wireNode = was.fromNode;
          s.wirePin = was.fromPin;
          s.wireFromOutput = true;
        } else {
          s.wireNode = hit.node;
          s.wirePin = hit.pin;
          s.wireFromOutput = hit.output;
        }
        s.drag = Drag::Wire;
      } else if (hit.node) {
        if (io.KeyCtrl || io.KeyShift) {
          if (!s.selected.erase(hit.node)) s.selected.insert(hit.node);
        } else if (!s.selected.count(hit.node)) {
          s.selected = {hit.node};
        }
        s.drag = Drag::Nodes;
        s.beforeDrag = mt::toJson(s.graph);
        s.dragFrom.clear();
        for (int id : s.selected)
          if (const mt::GraphNode* n = s.graph.find(id)) s.dragFrom[id] = n->position;
      } else {
        if (!io.KeyCtrl && !io.KeyShift) s.selected.clear();
        s.drag = Drag::Box;
      }
    } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) {
      s.drag = Drag::Pan;
      s.dragStart = mouseGraph;
      s.dragMoved = false;
      s.menuNode = hit.node;
    }
  }
  const bool leftDown = io.MouseDown[ImGuiMouseButton_Left], panDown = io.MouseDown[ImGuiMouseButton_Right] || io.MouseDown[ImGuiMouseButton_Middle];
  if (s.drag == Drag::Pan) {
    if (std::abs(io.MouseDelta.x) + std::abs(io.MouseDelta.y) > 0.0f && (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 3.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 3.0f)))
      s.dragMoved = true;
    if (s.dragMoved) s.scroll -= glm::vec2{io.MouseDelta.x, io.MouseDelta.y} / z;
    if (!panDown) {
      s.drag = Drag::None;
      if (!s.dragMoved && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {  // a right click that did not drag: the menu
        s.menuAt = mouseGraph;
        s.menuWire = false;
        if (s.menuNode) {
          if (!s.selected.count(s.menuNode)) s.selected = {s.menuNode};
          openNodeMenu = true;
        } else {
          openMenu = true;
        }
      }
    }
  } else if (s.drag == Drag::Nodes) {
    const glm::vec2 by = mouseGraph - s.dragStart;
    if (glm::length(by) * z > 3.0f) s.dragMoved = true;
    if (s.dragMoved)
      for (const auto& [id, from] : s.dragFrom)
        if (mt::GraphNode* n = s.graph.find(id)) n->position = glm::round((from + by) / 8.0f) * 8.0f;  // on an 8 unit grid
    if (!leftDown) {
      s.drag = Drag::None;
      if (s.dragMoved && s.beforeDrag != mt::toJson(s.graph)) {
        s.undo.push_back(s.beforeDrag);
        s.redo.clear();
      }
    }
  } else if (s.drag == Drag::Box) {
    const ImVec2 a = toScreen(s.dragStart), b = io.MousePos;
    const ImVec2 lo{std::min(a.x, b.x), std::min(a.y, b.y)}, hi{std::max(a.x, b.x), std::max(a.y, b.y)};
    if (hi.x - lo.x > 3.0f || hi.y - lo.y > 3.0f) {
      s.dragMoved = true;
      if (!io.KeyCtrl && !io.KeyShift) s.selected.clear();
      for (const auto& [id, box] : boxes)
        if (box.max.x >= lo.x && box.min.x <= hi.x && box.max.y >= lo.y && box.min.y <= hi.y) s.selected.insert(id);
    }
    if (!leftDown) s.drag = Drag::None;
  } else if (s.drag == Drag::Wire && !leftDown) {
    s.drag = Drag::None;
    if (hit.onPin && hit.output != s.wireFromOutput && hit.node != s.wireNode) {
      beginChange(s);
      const bool ok = s.wireFromOutput ? s.graph.connect(s.wireNode, s.wirePin, hit.node, hit.pin) : s.graph.connect(hit.node, hit.pin, s.wireNode, s.wirePin);
      if (!ok) {
        s.undo.pop_back();
        if (host.status) host.status("そこにはつなげません（自分の結果が自分に戻る輪になります）");
      }
    } else if (!hit.node && hovered) {  // let go over nothing: pick a node to make there, wired to this
      s.menuAt = mouseGraph;
      s.menuWire = true;
      openMenu = true;
    }
  }

  // ---- drawing: grid, wires, nodes
  dl->PushClipRect(origin, {origin.x + size.x, origin.y + size.y}, true);
  {
    const float small = 16.0f * z, big = 128.0f * z;
    const ImU32 minorCol = IM_COL32(255, 255, 255, 7), majorCol = IM_COL32(0, 0, 0, 90);
    if (small >= 7.0f)
      for (float x = std::fmod(-s.scroll.x * z, small); x < size.x; x += small) dl->AddLine({origin.x + x, origin.y}, {origin.x + x, origin.y + size.y}, minorCol);
    if (small >= 7.0f)
      for (float y = std::fmod(-s.scroll.y * z, small); y < size.y; y += small) dl->AddLine({origin.x, origin.y + y}, {origin.x + size.x, origin.y + y}, minorCol);
    for (float x = std::fmod(-s.scroll.x * z, big); x < size.x; x += big) dl->AddLine({origin.x + x, origin.y}, {origin.x + x, origin.y + size.y}, majorCol);
    for (float y = std::fmod(-s.scroll.y * z, big); y < size.y; y += big) dl->AddLine({origin.x, origin.y + y}, {origin.x + size.x, origin.y + y}, majorCol);
  }
  auto wire = [&](ImVec2 from, ImVec2 to, ImU32 color, float thickness) {
    const float bend = std::max(30.0f * z, std::abs(to.x - from.x) * 0.5f);
    dl->AddBezierCubic(from, {from.x + bend, from.y}, {to.x - bend, to.y}, to, color, thickness);
  };
  for (const mt::Link& l : s.graph.links) {
    ImU32 color = IM_COL32(190, 190, 190, 255);
    if (auto it = s.compiled.pinTypes.find(mt::outputKey(l.fromNode, l.fromPin)); it != s.compiled.pinTypes.end()) color = typeColor(it->second);
    wire(pinPos(l.fromNode, l.fromPin, true), pinPos(l.toNode, l.toPin, false), color, 2.2f * z);
  }
  std::set<int> withError, withHint;
  for (const mt::Issue& i : s.compiled.issues) (i.error ? withError : withHint).insert(i.node);
  for (const mt::GraphNode& n : s.graph.nodes) {
    const mt::NodeType* t = mt::findNodeType(n.type);
    const NodeBox& b = boxes[n.id];
    if (b.max.x < origin.x || b.min.x > origin.x + size.x || b.max.y < origin.y || b.min.y > origin.y + size.y) continue;
    const bool selected = s.selected.count(n.id) != 0;
    const float round = 5.0f * z;
    dl->AddRectFilled({b.min.x + 3.0f * z, b.min.y + 4.0f * z}, {b.max.x + 3.0f * z, b.max.y + 4.0f * z}, IM_COL32(0, 0, 0, 90), round);  // a soft shadow
    dl->AddRectFilled(b.min, b.max, ui::toU32(p.panel, 0.97f), round);
    const ImVec4 cat = categoryColor(t ? t->category : std::string{});
    dl->AddRectFilled(b.min, {b.max.x, b.min.y + titleH}, ui::toU32(ImVec4{cat.x * 0.55f, cat.y * 0.55f, cat.z * 0.55f, 1.0f}), round, ImDrawFlags_RoundCornersTop);
    const std::string nodeTitle = t ? (ja ? t->labelJa : t->labelEn) : n.type + T(ja, "（知らない種類）", " (unknown)");
    dl->AddText({b.min.x + pad, b.min.y + (titleH - ImGui::GetTextLineHeight()) * 0.5f}, IM_COL32(255, 255, 255, 240), nodeTitle.c_str());
    if (t) {
      for (std::size_t i = 0; i < t->inputs.size(); ++i) {
        const mt::InputDef& in = t->inputs[i];
        const ImVec2 c = b.inputs[i];
        const bool wired = s.graph.linkTo(n.id, in.id) != nullptr;
        const ImU32 color = kindColor(in.kind);
        if (wired) dl->AddCircleFilled(c, pinR, color, 14);
        else {
          dl->AddCircleFilled(c, pinR, ui::toU32(p.recessed), 14);
          dl->AddCircle(c, pinR, color, 14, 1.6f * z);
        }
        dl->AddText({c.x + pinR + 5.0f * z, c.y - ImGui::GetTextLineHeight() * 0.5f}, ui::toU32(wired || !in.editable ? p.foreground : p.foregroundDim), (ja ? in.labelJa : in.labelEn).c_str());
      }
      for (std::size_t i = 0; i < t->outputs.size(); ++i) {
        const mt::OutputDef& o = t->outputs[i];
        const ImVec2 c = b.outputs[i];
        ImU32 color = kindColor(o.kind);
        if (auto it = s.compiled.pinTypes.find(mt::outputKey(n.id, o.id)); it != s.compiled.pinTypes.end()) color = typeColor(it->second);
        dl->AddCircleFilled(c, pinR, color, 14);
        const char* label = (ja ? o.labelJa : o.labelEn).c_str();
        dl->AddText({c.x - pinR - 5.0f * z - ImGui::CalcTextSize(label).x, c.y - ImGui::GetTextLineHeight() * 0.5f}, ui::toU32(p.foreground), label);
      }
      // the node's own value: a number, a name, a file - or its color
      const std::size_t rows = std::max(t->inputs.size(), t->outputs.size());
      float y = b.min.y + titleH + static_cast<float>(rows) * rowH;
      const std::string value = valueText(s.graph, n, *t);
      if (!value.empty()) {
        dl->AddText({b.min.x + pad, y + (rowH - ImGui::GetTextLineHeight()) * 0.5f}, ui::toU32(p.accentWhite, 0.85f), value.c_str());
        y += rowH;
      }
      if (showsColor(*t)) {
        const glm::vec4 v = s.graph.value(n, "value");
        dl->AddRectFilled({b.min.x + pad, y + 2.0f * z}, {b.max.x - pad, y + rowH - 2.0f * z},
                          ImGui::ColorConvertFloat4ToU32(ImVec4{std::min(v.x, 1.0f), std::min(v.y, 1.0f), std::min(v.z, 1.0f), 1.0f}), 2.0f * z);
      }
    }
    const ImU32 outline = withError.count(n.id) ? ui::toU32(p.error) : selected ? ui::toU32(p.accentOrange) : withHint.count(n.id) ? ui::toU32(p.warning, 0.8f) : IM_COL32(0, 0, 0, 150);
    dl->AddRect(b.min, b.max, outline, round, 0, (selected || withError.count(n.id) ? 2.0f : 1.0f) * std::max(z, 0.7f));
  }
  if (s.drag == Drag::Wire) {
    const ImVec2 from = pinPos(s.wireNode, s.wirePin, s.wireFromOutput);
    if (s.wireFromOutput) wire(from, io.MousePos, IM_COL32(255, 255, 255, 220), 2.2f * z);
    else wire(io.MousePos, from, IM_COL32(255, 255, 255, 220), 2.2f * z);
  }
  if (s.drag == Drag::Box && s.dragMoved) {
    const ImVec2 a = toScreen(s.dragStart), b = io.MousePos;
    dl->AddRectFilled(a, b, ui::toU32(p.primary, 0.15f));
    dl->AddRect(a, b, ui::toU32(p.primary, 0.9f));
  }
  dl->PopClipRect();
  ImGui::SetWindowFontScale(1.0f);
  // a tip for what is under the mouse
  if (hovered && s.drag == Drag::None && hit.node && !hit.onPin) {
    const mt::GraphNode* n = s.graph.find(hit.node);
    const mt::NodeType* t = n ? mt::findNodeType(n->type) : nullptr;
    std::string tip = t ? t->noteJa : std::string{};
    for (const mt::Issue& i : s.compiled.issues)
      if (i.node == hit.node) tip += (tip.empty() ? "" : "\n") + std::string(i.error ? "エラー: " : "ヒント: ") + i.textJa;
    if (!tip.empty()) ImGui::SetTooltip("%s", tip.c_str());
  }

  // ---- menus (opened here, inside the graph's own window)
  if (openMenu) {
    s.search[0] = '\0';
    ImGui::OpenPopup("##addnode");
  }
  if (openNodeMenu) ImGui::OpenPopup("##nodemenu");
  auto addNode = [&](const mt::NodeType& t, glm::vec2 at) {
    beginChange(s);
    const int id = s.graph.add(t.id, glm::round(at / 8.0f) * 8.0f).id;
    if (s.menuWire) {  // made by letting a wire go: wire it to the first pin that takes it
      if (s.wireFromOutput && !t.inputs.empty()) s.graph.connect(s.wireNode, s.wirePin, id, t.inputs.front().id);
      else if (!s.wireFromOutput && !t.outputs.empty()) s.graph.connect(id, t.outputs.front().id, s.wireNode, s.wirePin);
    }
    s.selected = {id};
    s.menuWire = false;
  };
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{8.0f, 8.0f});
  if (ImGui::BeginPopup("##addnode")) {
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(220.0f);
    ImGui::InputTextWithHint("##search", T(ja, "ノードを探す", "Search nodes"), s.search, sizeof(s.search));
    std::string needle = s.search;
    std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    auto matches = [&](const mt::NodeType& t) {
      if (needle.empty()) return true;
      std::string hay = t.id + " " + t.labelEn + " " + t.labelJa;
      std::transform(hay.begin(), hay.end(), hay.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
      return hay.find(needle) != std::string::npos;
    };
    for (const mt::CategoryInfo& cat : mt::categories()) {
      if (std::string(cat.id) == "output") continue;
      const bool searching = !needle.empty();
      if (!searching && !ImGui::BeginMenu(T(ja, cat.labelJa, cat.labelEn))) continue;
      for (const mt::NodeType& t : mt::nodeTypes()) {
        if (t.category != cat.id || !matches(t)) continue;
        ui::colorChip(categoryColor(t.category));
        if (ImGui::MenuItem((std::string(ja ? t.labelJa : t.labelEn) + "##" + t.id).c_str(), ja ? t.labelEn.c_str() : nullptr)) {
          addNode(t, s.menuAt);
          ImGui::CloseCurrentPopup();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t.noteJa.c_str());
      }
      if (!searching) ImGui::EndMenu();
    }
    ImGui::EndPopup();
  } else {
    s.menuWire = false;
  }
  if (ImGui::BeginPopup("##nodemenu")) {
    if (ImGui::MenuItem(T(ja, "複製", "Duplicate"), "Ctrl+D")) wantDuplicate = true;
    if (ImGui::MenuItem(T(ja, "入ってくる線を外す", "Break incoming wires"))) {
      beginChange(s);
      for (int id : s.selected) s.graph.links.erase(std::remove_if(s.graph.links.begin(), s.graph.links.end(), [&](const mt::Link& l) { return l.toNode == id; }), s.graph.links.end());
    }
    ImGui::Separator();
    if (ImGui::MenuItem(T(ja, "削除", "Delete"), "Del")) wantDelete = true;
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar();
  ImGui::EndChild();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  ImGui::SameLine();

  // ---------------------------------------------------------------- right: every kind of node
  ImGui::BeginChild("##palette", {0.0f, bodyH}, ImGuiChildFlags_None);
  ui::sectionLabel(T(ja, "ノードの種類", "Nodes"));
  ImGui::TextDisabled("%s", T(ja, "クリックでグラフに足す", "Click to add to the graph"));
  for (const mt::CategoryInfo& cat : mt::categories()) {
    if (std::string(cat.id) == "output") continue;
    if (!ui::collapsingHeader(T(ja, cat.labelJa, cat.labelEn), cat.id == std::string("math") || cat.id == std::string("vector") ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) continue;
    for (const mt::NodeType& t : mt::nodeTypes()) {
      if (t.category != cat.id) continue;
      ui::colorChip(categoryColor(t.category));
      if (ImGui::Selectable((std::string(ja ? t.labelJa : t.labelEn) + "##" + t.id).c_str())) {
        s.menuWire = false;
        // in the middle of the view, a little further down each time so they do not pile up exactly
        const glm::vec2 middle = s.scroll + glm::vec2{size.x, size.y} * 0.5f / s.zoom;
        addNode(t, middle + glm::vec2{-60.0f, static_cast<float>(s.graph.nodes.size() % 7) * 24.0f - 72.0f});
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t.noteJa.c_str());
    }
  }
  ImGui::EndChild();

  // ---------------------------------------------------------------- below: what is wrong
  if (issuesH > 0.0f) {
    ImGui::BeginChild("##issues", {0.0f, 0.0f}, ImGuiChildFlags_Borders);
    if (!s.shaderError.empty()) ImGui::TextColored(p.error, "%s %s", T(ja, "グラフィックカードがシェーダーを受け付けませんでした:", "The graphics card refused the shader:"), s.shaderError.c_str());
    for (const mt::Issue& i : s.compiled.issues) {
      const mt::GraphNode* n = s.graph.find(i.node);
      const mt::NodeType* t = n ? mt::findNodeType(n->type) : nullptr;
      ImGui::PushStyleColor(ImGuiCol_Text, i.error ? p.error : p.warning);
      const std::string line = std::string(i.error ? T(ja, "エラー", "Error") : T(ja, "ヒント", "Hint")) + (t ? "（" + (ja ? t->labelJa : t->labelEn) + "）: " : ": ") + i.textJa;
      if (ImGui::Selectable((line + "##" + std::to_string(&i - s.compiled.issues.data())).c_str()) && n) {  // click: go to that node
        s.selected = {n->id};
        s.scroll = n->position - glm::vec2{size.x, size.y} * 0.4f / s.zoom;
      }
      ImGui::PopStyleColor();
    }
    ImGui::EndChild();
  }

  // ---------------------------------------------------------------- what the keys and menus asked for
  if (wantUndo) stepBack(s, s.undo, s.redo);
  if (wantRedo) stepBack(s, s.redo, s.undo);
  if (wantDelete && !s.selected.empty()) {
    beginChange(s);
    int kept = 0;
    for (int id : s.selected) kept += s.graph.remove(id) ? 0 : 1;
    s.selected.clear();
    if (kept > 0 && host.status) host.status("「マテリアルの出力」は消せません");
  }
  if (wantDuplicate && !s.selected.empty()) {
    beginChange(s);
    std::map<int, int> copyOf;
    for (int id : s.selected) {
      const mt::GraphNode* n = s.graph.find(id);
      if (!n || n->type == "Output") continue;
      const mt::GraphNode source = *n;  // (add() may move the nodes in memory)
      mt::GraphNode& copy = s.graph.add(source.type, source.position + glm::vec2{32.0f, 32.0f});
      copy.values = source.values;
      copy.texts = source.texts;
      copyOf[id] = copy.id;
    }
    const std::vector<mt::Link> links = s.graph.links;
    for (const mt::Link& l : links)  // wires between the copied nodes are copied; wires coming in from outside too
      if (copyOf.count(l.toNode)) s.graph.connect(copyOf.count(l.fromNode) ? copyOf[l.fromNode] : l.fromNode, l.fromPin, copyOf[l.toNode], l.toPin);
    s.selected.clear();
    for (const auto& [from, to] : copyOf) s.selected.insert(to);
  }
  if (wantSave) {
    std::string error;
    const bool wasNew = s.path.empty();
    if (saveGraph(s, &error)) {
      if (host.status) host.status(s.path + (wasNew ? " として保存しました" : " を保存しました"));
    } else if (host.status) {
      host.status("保存できませんでした: " + error);
    }
  }
  (void)ctx;
  ImGui::End();
}

}  // namespace sandbox_modules::detail

#endif  // DEVIBE_MODULE_MATERIAL
