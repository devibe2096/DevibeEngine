// Materials made of nodes, the parts that need no graphics card: the steps a material is made of
// (checked and run on the CPU), the lighting formula, the node types, editing and saving a graph,
// compiling a graph to steps, and the ready-made materials. The graphics card's result is compared
// with the CPU's by the sandbox test "material check".

#include <cmath>
#include <set>

#include "devibe/material/material.h"
#include "devibe/render/material_ir.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::material;
using render::MatInstr;
using render::MatOp;
using render::MatType;

namespace {
bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }
bool near(glm::vec3 a, glm::vec3 b, float eps = 1e-4f) { return glm::distance(a, b) <= eps; }

MatInstr constant(glm::vec4 v, MatType type) {
  MatInstr i;
  i.op = MatOp::Constant;
  i.type = type;
  i.value = v;
  return i;
}
MatInstr op(MatOp o, MatType type, int a = -1, int b = -1, int c = -1) {
  MatInstr i;
  i.op = o;
  i.type = type;
  i.a = a;
  i.b = b;
  i.c = c;
  return i;
}

int errorCount(const Compiled& c) {
  int n = 0;
  for (const Issue& i : c.issues) n += i.error ? 1 : 0;
  return n;
}

// The value a node's output pin has at a point.
glm::vec4 pinValue(const Compiled& c, int node, const char* pin, const render::MatInputs& in = {}) {
  auto it = c.pinSteps.find(outputKey(node, pin));
  return it == c.pinSteps.end() ? glm::vec4{-999.0f} : render::evaluateMaterialStep(c.program, in, it->second);
}
}  // namespace

TEST_CASE(steps_are_checked_and_run) {
  render::MaterialProgram p;
  p.code = {constant({0.2f, 0.4f, 0.6f, 0.0f}, MatType::Vec3), constant({2.0f, 0, 0, 0}, MatType::Float), op(MatOp::Splat, MatType::Vec3, 1),
            op(MatOp::Mul, MatType::Vec3, 0, 2), op(MatOp::Length, MatType::Float, 0)};
  p.baseColor = 3;
  p.roughness = 4;
  CHECK(render::checkMaterial(p).empty());
  const render::MatSurface s = render::evaluateMaterial(p, {});
  CHECK(near(s.baseColor, {0.4f, 0.8f, 1.2f}) && near(s.roughness, std::sqrt(0.56f)));
  CHECK(near(s.metallic, 0.0f) && near(s.specular, 0.5f) && near(s.opacity, 1.0f));  // not given: the defaults

  // what is not well formed is refused, and evaluating it gives the defaults
  render::MaterialProgram bad = p;
  bad.code[3].b = 1;  // vec3 * float without widening
  CHECK(!render::checkMaterial(bad).empty());
  CHECK(near(render::evaluateMaterial(bad, {}).baseColor, glm::vec3{0.8f}));
  bad = p;
  bad.code[2].a = 3;  // uses a later step
  CHECK(!render::checkMaterial(bad).empty());
  bad = p;
  bad.baseColor = 1;  // a float where a color is needed
  CHECK(!render::checkMaterial(bad).empty());
  bad = p;
  bad.code.push_back(op(MatOp::Texture, MatType::Vec4, 0));  // no such texture, and not a vec2
  CHECK(!render::checkMaterial(bad).empty());
}

TEST_CASE(careful_arithmetic) {
  // nothing divides by zero or takes roots of negative numbers
  render::MaterialProgram p;
  p.code = {constant({1.0f, -4.0f, 0.0f, 0.0f}, MatType::Vec3), constant({0.0f, 2.0f, 0.0f, 0.0f}, MatType::Vec3), op(MatOp::Div, MatType::Vec3, 0, 1),
            op(MatOp::Sqrt, MatType::Vec3, 0), op(MatOp::Mod, MatType::Vec3, 0, 1), op(MatOp::Normalize, MatType::Vec3, 1), op(MatOp::Pow, MatType::Vec3, 0, 1),
            op(MatOp::SmoothStep, MatType::Vec3, 1, 1, 0), op(MatOp::Swizzle, MatType::Vec2, 0), op(MatOp::Append, MatType::Vec3, 8, 4)};
  p.code[8].mask = {1, 0, 0, 0};
  p.code[9].type = MatType::Vec4;  // vec2 + vec3 would be 5: refused below
  CHECK(!render::checkMaterial(p).empty());
  p.code.pop_back();
  CHECK(render::checkMaterial(p).empty());
  CHECK(near(glm::vec3{render::evaluateMaterialStep(p, {}, 2)}, {0.0f, -2.0f, 0.0f}));
  CHECK(near(glm::vec3{render::evaluateMaterialStep(p, {}, 3)}, {1.0f, 0.0f, 0.0f}));
  CHECK(near(glm::vec3{render::evaluateMaterialStep(p, {}, 4)}, {0.0f, 0.0f, 0.0f}));  // 1 mod 0 = 0, -4 mod 2 = 0
  CHECK(near(glm::vec3{render::evaluateMaterialStep(p, {}, 5)}, {0.0f, 1.0f, 0.0f}));
  CHECK(near(glm::vec3{render::evaluateMaterialStep(p, {}, 6)}, {1.0f, 0.0f, 1.0f}));  // 1^0, 0^2 (negative base counts as 0), 0^0
  CHECK(near(glm::vec3{render::evaluateMaterialStep(p, {}, 7)}, {1.0f, 0.0f, 1.0f}));  // equal edges: a plain step
  CHECK(near(render::evaluateMaterialStep(p, {}, 8).x, -4.0f) && near(render::evaluateMaterialStep(p, {}, 8).y, 1.0f));
}

TEST_CASE(patterns) {
  // noise: 0..1, smooth, the same at the same place, different elsewhere
  float lo = 1.0f, hi = 0.0f, jump = 0.0f, last = render::materialNoise({0.0f, 0.3f, 0.7f});
  for (int i = 1; i <= 2000; ++i) {
    const float v = render::materialNoise({static_cast<float>(i) * 0.013f, 0.3f, 0.7f});
    lo = std::min(lo, v);
    hi = std::max(hi, v);
    jump = std::max(jump, std::fabs(v - last));
    last = v;
  }
  CHECK(lo >= 0.0f && hi <= 1.0f && hi - lo > 0.5f && jump < 0.05f);
  CHECK(render::materialNoise({1.5f, 2.5f, -3.5f}) == render::materialNoise({1.5f, 2.5f, -3.5f}));
  CHECK(render::materialNoise({1.5f, 2.5f, -3.5f}) != render::materialNoise({7.5f, 2.5f, -3.5f}));
  CHECK(near(render::materialChecker({0.5f, 0.5f}), 0.0f) && near(render::materialChecker({1.5f, 0.5f}), 1.0f) && near(render::materialChecker({1.5f, 1.5f}), 0.0f));
  CHECK(near(render::materialChecker({-0.5f, 0.5f}), 1.0f));
  // world UV: the flat projection that faces the surface
  CHECK(render::materialWorldUV({1, 2, 3}, {0, 1, 0}) == glm::vec2(1, 3));
  CHECK(render::materialWorldUV({1, 2, 3}, {1, 0, 0}) == glm::vec2(3, 2));
  CHECK(render::materialWorldUV({1, 2, 3}, {0, 0, -1}) == glm::vec2(1, 2));
}

TEST_CASE(lighting) {
  const glm::vec3 n{0, 1, 0}, white{1.0f};
  render::MatSurface plastic;
  plastic.baseColor = {0.8f, 0.1f, 0.1f};
  plastic.roughness = 0.6f;
  // a light behind the surface gives nothing; never negative
  CHECK(render::shadeSurface(plastic, n, {0, 1, 0}, {0, -1, 0}, white) == glm::vec3{0.0f});
  // seen from the side, away from the highlight: the surface's own red
  const glm::vec3 lit = render::shadeSurface(plastic, n, glm::normalize(glm::vec3{1.0f, 0.3f, 0}), glm::normalize(glm::vec3{0, 1, 1}), white);
  CHECK(lit.r > 0.0f && lit.g > 0.0f && lit.r > lit.g * 2.0f);
  // in the mirror direction a white highlight comes on top (green rises more than red does)
  const glm::vec3 shiny = render::shadeSurface(plastic, n, glm::normalize(glm::vec3{0, 1, -1}), glm::normalize(glm::vec3{0, 1, 1}), white);
  CHECK(shiny.g > lit.g * 2.0f && shiny.r - lit.r < (shiny.g - lit.g) * 1.5f);
  // twice the light, twice the result
  CHECK(near(render::shadeSurface(plastic, n, {0, 1, 0}, {0, 1, 0}, white * 2.0f), render::shadeSurface(plastic, n, {0, 1, 0}, {0, 1, 0}, white) * 2.0f));
  // a smooth surface has a small bright highlight, a rough one a wide dim one
  render::MatSurface smooth = plastic, rough = plastic;
  smooth.baseColor = rough.baseColor = glm::vec3{0.0f};
  smooth.roughness = 0.15f;
  rough.roughness = 0.9f;
  const glm::vec3 mirror = glm::normalize(glm::vec3{0.5f, 1, 0}), light = glm::normalize(glm::vec3{-0.5f, 1, 0}), off = glm::normalize(glm::vec3{0.5f, 1, 0.6f});
  CHECK(render::shadeSurface(smooth, n, mirror, light, white).r > render::shadeSurface(rough, n, mirror, light, white).r * 5.0f);
  CHECK(render::shadeSurface(smooth, n, off, light, white).r < render::shadeSurface(rough, n, off, light, white).r);
  // a metal has no color of its own under the light, only its colored mirror image
  render::MatSurface gold;
  gold.baseColor = {1.0f, 0.77f, 0.34f};
  gold.metallic = 1.0f;
  gold.roughness = 0.9f;
  const glm::vec3 g = render::shadeSurface(gold, n, {0, 1, 0}, {0, 1, 0}, white);
  CHECK(g.r > g.b * 2.0f && g.r < 0.5f);
}

TEST_CASE(node_types_are_sound) {
  std::set<std::string> ids, cats;
  for (const CategoryInfo& c : categories()) cats.insert(c.id);
  int outputs = 0;
  for (const NodeType& t : nodeTypes()) {
    CHECK(ids.insert(t.id).second);  // no two with the same id
    CHECK(cats.count(t.category) == 1);
    CHECK(!t.labelJa.empty() && !t.noteJa.empty());
    outputs += t.id == "Output" ? 1 : 0;
    std::set<std::string> names;
    for (const InputDef& i : t.inputs) CHECK(names.insert(i.id).second);
    for (const FieldDef& f : t.fields) CHECK(names.insert(f.id).second);  // inputs and fields share the node's values
    std::set<std::string> outs;
    for (const OutputDef& o : t.outputs) CHECK(outs.insert(o.id).second);
    CHECK(t.id == "Output" || !t.outputs.empty());
  }
  CHECK(outputs == 1 && nodeTypes().size() >= 40);
  CHECK(findNodeType("Multiply") && !findNodeType("NoSuchNode"));
}

TEST_CASE(editing_a_graph) {
  Graph g = emptyGraph();
  const int out = g.output()->id;
  const int color = g.add("Constant3", {10, 20}).id;
  const int twice = g.add("Multiply").id;
  CHECK(g.nodes.size() == 3 && color != twice && color != out);
  CHECK(g.connect(color, "out", twice, "a") && g.connect(twice, "out", out, "baseColor"));
  CHECK(!g.connect(color, "nothing", twice, "a") && !g.connect(color, "out", twice, "nothing") && !g.connect(color, "out", 99, "a"));
  CHECK(!g.connect(twice, "out", twice, "b"));  // into itself
  const int more = g.add("Add").id;
  CHECK(g.connect(twice, "out", more, "a") && !g.connect(more, "out", twice, "b"));  // a loop is refused
  // an input takes one wire: a new one replaces the old one
  const int other = g.add("Constant3").id;
  CHECK(g.connect(other, "out", twice, "a") && g.links.size() == 3 && g.linkTo(twice, "a")->fromNode == other);
  // values: the stored one, else the type's default
  CHECK(near(g.value(*g.find(twice), "b").x, 1.0f) && near(g.value(*g.find(more), "b").x, 0.0f));
  g.find(twice)->values["b"] = glm::vec4{3.0f, 0, 0, 0};
  CHECK(near(g.value(*g.find(twice), "b").x, 3.0f));
  CHECK(g.text(*g.find(g.add("ScalarParameter").id), "name") == "Param");
  // removing a node takes its wires along; the output stays
  CHECK(g.remove(twice) && !g.find(twice) && g.links.empty());
  CHECK(!g.remove(out) && g.output());
  CHECK(g.disconnect(out, "baseColor") == false);
}

TEST_CASE(json_round_trip) {
  for (int i = 0; i < static_cast<int>(Template::Count); ++i) {
    const Graph g = makeTemplate(static_cast<Template>(i));
    Graph back;
    std::string error;
    CHECK(fromJson(toJson(g), back, &error) && back == g);
  }
  Graph g;
  std::string error;
  CHECK(!fromJson("not json", g, &error) && !error.empty());
  CHECK(!fromJson(R"({"format":"something-else"})", g, &error));
  // a file that names pins that are not there (an older or newer version) still loads; such wires are left out
  CHECK(fromJson(R"({"format":"devibe-material","nodes":[{"id":1,"type":"Output"},{"id":2,"type":"Constant3","values":{"value":[1,0,0]}}],
                     "links":[{"from":2,"out":"out","to":1,"in":"baseColor"},{"from":2,"out":"gone","to":1,"in":"emissive"}]})", g, &error));
  CHECK(g.nodes.size() == 2 && g.links.size() == 1);
  // a file without an output node gets one
  CHECK(fromJson(R"({"format":"devibe-material","nodes":[]})", g, &error) && g.output());
}

TEST_CASE(compiling) {
  Graph g = emptyGraph();
  const int out = g.output()->id;
  // an empty graph: the defaults
  Compiled c = compile(g);
  CHECK(c.ok && c.program.code.empty() && near(render::evaluateMaterial(c.program, {}).baseColor, glm::vec3{0.8f}));

  // a number times a color is a color (the number widens)
  const int color = g.add("Constant3").id;
  g.find(color)->values["value"] = {0.2f, 0.4f, 0.6f, 0.0f};
  const int twice = g.add("Multiply").id;
  g.find(twice)->values["b"] = {2.0f, 0, 0, 0};
  g.connect(color, "out", twice, "a");
  g.connect(twice, "out", out, "baseColor");
  g.find(out)->values["roughness"] = {0.25f, 0, 0, 0};  // a value typed on the output node itself
  c = compile(g);
  render::MatSurface s = render::evaluateMaterial(c.program, {});
  CHECK(c.ok && near(s.baseColor, {0.4f, 0.8f, 1.2f}) && near(s.roughness, 0.25f));
  CHECK(c.pinTypes.at(outputKey(twice, "out")) == MatType::Vec3);

  // a single number into the color pin: gray. A color with opacity: cut to the color.
  g.connect(g.add("Constant").id, "out", out, "emissive");
  g.find(g.linkTo(out, "emissive")->fromNode)->values["value"] = {0.5f, 0, 0, 0};
  const int rgba = g.add("Constant4").id;
  g.find(rgba)->values["value"] = {1.0f, 0.5f, 0.25f, 0.1f};
  g.connect(rgba, "out", out, "baseColor");
  g.connect(rgba, "a", out, "opacity");
  c = compile(g);
  s = render::evaluateMaterial(c.program, {});
  CHECK(c.ok && near(s.emissive, glm::vec3{0.5f}) && near(s.baseColor, {1.0f, 0.5f, 0.25f}) && near(s.opacity, 0.1f));

  // two numbers where a color is needed do not fit, and the error names the output node
  const int uv = g.add("TexCoord").id;
  g.connect(uv, "out", out, "baseColor");
  c = compile(g);
  CHECK(!c.ok && errorCount(c) == 1 && c.issues[0].node == out);
  // vectors of different lengths do not add; the error names the adding node
  const int sum = g.add("Add").id;
  g.connect(uv, "out", sum, "a");
  g.connect(color, "out", sum, "b");
  g.connect(sum, "out", out, "baseColor");
  c = compile(g);
  CHECK(!c.ok && c.issues[0].node == sum);
  // nodes that are not connected to the output are not compiled, whatever state they are in
  g.connect(color, "out", out, "baseColor");
  c = compile(g);
  CHECK(c.ok);
}

TEST_CASE(masks_appends_and_coordinates) {
  Graph g = emptyGraph();
  const int out = g.output()->id;
  const int pos = g.add("WorldPosition").id;
  const int xz = g.add("Mask").id;  // X and Z of the position
  g.find(xz)->values["y"] = glm::vec4{0.0f};
  g.find(xz)->values["z"] = glm::vec4{1.0f, 0, 0, 0};
  g.connect(pos, "out", xz, "a");
  const int height = g.add("Mask").id;  // only Y
  g.find(height)->values["x"] = glm::vec4{0.0f};
  g.connect(pos, "out", height, "a");
  const int joined = g.add("Append").id;
  g.connect(xz, "out", joined, "a");
  g.connect(height, "out", joined, "b");
  g.connect(joined, "out", out, "baseColor");
  Compiled c = compile(g);
  render::MatInputs in;
  in.worldPosition = {1.0f, 2.0f, 3.0f};
  CHECK(c.ok && near(render::evaluateMaterial(c.program, in).baseColor, {1.0f, 3.0f, 2.0f}));
  CHECK(c.pinTypes.at(outputKey(xz, "out")) == MatType::Vec2 && c.pinTypes.at(outputKey(height, "out")) == MatType::Float);
  // asking a position for its fourth number is an error
  g.find(height)->values["w"] = glm::vec4{1.0f, 0, 0, 0};
  CHECK(!compile(g).ok);
  g.find(height)->values.erase("w");

  // tiling, a checkerboard over it, and time moving a panner
  const int uv = g.add("TexCoord").id;
  g.find(uv)->values["tiling"] = {4.0f, 2.0f, 0, 0};
  const int checker = g.add("Checker").id;
  g.find(checker)->values["count"] = {1.0f, 0, 0, 0};
  g.connect(uv, "out", checker, "uv");
  const int pan = g.add("Panner").id;
  g.find(pan)->values["speed"] = {0.5f, -1.0f, 0, 0};
  g.connect(checker, "out", out, "metallic");
  g.connect(pan, "out", g.add("Length").id, "a");
  g.connect(g.nodes.back().id, "out", out, "roughness");
  c = compile(g);
  in.uv = {0.3f, 0.3f};  // -> 1.2, 0.6: square (1, 0), which is a white one
  in.time = 0.0f;
  CHECK(c.ok && near(render::evaluateMaterial(c.program, in).metallic, 1.0f));
  CHECK(near(glm::vec2{pinValue(c, pan, "out", in)}.x, 0.3f));
  in.time = 2.0f;
  CHECK(near(glm::vec2{pinValue(c, pan, "out", in)}.x, 1.3f) && near(glm::vec2{pinValue(c, pan, "out", in)}.y, -1.7f));
}

TEST_CASE(parameters_and_textures) {
  Graph g = emptyGraph();
  const int out = g.output()->id;
  auto param = [&](const char* type, const char* name, glm::vec4 v) {
    GraphNode& n = g.add(type);
    n.texts["name"] = name;
    n.values["value"] = v;
    return n.id;
  };
  const int tint = param("ColorParameter", "Tint", {0.5f, 1.0f, 0.25f, 0.8f});
  const int shine = param("ScalarParameter", "Shine", {0.3f, 0, 0, 0});
  const int shineAgain = param("ScalarParameter", "Shine", {0.9f, 0, 0, 0});  // the same name: the same parameter
  g.connect(tint, "rgb", out, "baseColor");
  g.connect(tint, "a", out, "opacity");
  g.connect(shine, "out", out, "roughness");
  g.connect(shineAgain, "out", out, "metallic");
  Compiled c = compile(g);
  CHECK(c.ok && c.program.params.size() == 2 && c.program.params[0].name == "Tint" && c.program.params[1].name == "Shine");
  render::MatSurface s = render::evaluateMaterial(c.program, {});
  CHECK(near(s.baseColor, {0.5f, 1.0f, 0.25f}) && near(s.opacity, 0.8f) && near(s.roughness, 0.3f) && near(s.metallic, 0.3f));
  // other values for the parameters, without compiling again
  render::MatInputs in;
  in.params = {{1.0f, 0.0f, 0.0f, 0.5f}, {0.7f, 0, 0, 0}};
  s = render::evaluateMaterial(c.program, in);
  CHECK(near(s.baseColor, {1.0f, 0.0f, 0.0f}) && near(s.roughness, 0.7f));
  // one name for a number and a color is an error
  g.find(shineAgain)->texts["name"] = "Tint";
  CHECK(!compile(g).ok);
  g.remove(shineAgain);

  // a picture: the file becomes a texture slot (the same file once); without a file it is white, with a hint
  const int picture = g.add("TextureSample").id;
  g.connect(picture, "rgb", out, "emissive");
  c = compile(g);
  CHECK(c.ok && c.program.textures.empty() && c.issues.size() == 1 && !c.issues[0].error && c.issues[0].node == picture);
  g.find(picture)->texts["file"] = "textures/wall.png";
  const int again = g.add("TextureSample").id;
  g.find(again)->texts["file"] = "textures/wall.png";
  g.connect(again, "a", out, "specular");
  const int sharp = g.add("TextureSample").id;
  g.find(sharp)->texts["file"] = "textures/wall.png";
  g.find(sharp)->values["pixel"] = {1.0f, 0, 0, 0};
  g.connect(sharp, "r", out, "metallic");
  c = compile(g);
  const std::set<std::string> files(c.program.textures.begin(), c.program.textures.end());
  CHECK(c.ok && c.program.textures.size() == 2 && files.count("textures/wall.png") == 1 && files.count("textures/wall.png#pixel") == 1);
  in = {};
  in.uv = {0.25f, 0.75f};
  in.sample = [](int, glm::vec2 uv) { return glm::vec4{uv.x, uv.y, 0.0f, 0.5f}; };
  s = render::evaluateMaterial(c.program, in);
  CHECK(near(s.emissive, {0.25f, 0.75f, 0.0f}) && near(s.specular, 0.5f) && near(s.metallic, 0.25f));
  // the thing's own picture (a sprite): slot -1
  const int own = g.add("ItemTexture").id;
  g.connect(own, "rgb", out, "baseColor");
  c = compile(g);
  in.sample = [](int slot, glm::vec2) { return slot < 0 ? glm::vec4{0.1f, 0.2f, 0.3f, 1.0f} : glm::vec4{0.0f}; };
  CHECK(c.ok && near(render::evaluateMaterial(c.program, in).baseColor, {0.1f, 0.2f, 0.3f}));
}

TEST_CASE(a_loop_in_a_file_is_reported) {
  // (connect() refuses loops, but a file written by hand could have one)
  Graph g = emptyGraph();
  const int a = g.add("Add").id, b = g.add("Add").id;
  g.links.push_back({a, "out", b, "a"});
  g.links.push_back({b, "out", a, "a"});
  g.links.push_back({b, "out", g.output()->id, "roughness"});
  const Compiled c = compile(g);
  CHECK(!c.ok && errorCount(c) >= 1);
}

TEST_CASE(ready_made_materials) {
  render::MatInputs in;
  in.worldPosition = {1.3f, 0.4f, 2.6f};
  in.uv = {0.3f, 0.6f};
  for (int i = 0; i < static_cast<int>(Template::Count); ++i) {
    const Template t = static_cast<Template>(i);
    const Compiled c = compile(makeTemplate(t));
    CHECK(c.ok && errorCount(c) == 0);
    CHECK(templateFromName(templateName(t)) == t && templateLabelJa(t)[0] != '\0');
  }
  CHECK(templateFromName("NoSuch") == Template::Count);
  const render::MatSurface metal = render::evaluateMaterial(compile(makeTemplate(Template::Metal)).program, in);
  CHECK(near(metal.metallic, 1.0f) && near(metal.roughness, 0.25f) && metal.baseColor.r > metal.baseColor.b);
  // the glow pulses with time
  const Compiled glow = compile(makeTemplate(Template::Glow));
  in.time = 0.5f;  // a quarter of the 2 second wave: brightest
  const float bright = render::evaluateMaterial(glow.program, in).emissive.b;
  in.time = 1.5f;  // darkest
  CHECK(bright > 2.5f && render::evaluateMaterial(glow.program, in).emissive.b < 0.05f);
  // water is see-through, the hologram adds light without being lit, the dissolve has holes
  const Compiled water = compile(makeTemplate(Template::Water));
  const render::MatSurface w = render::evaluateMaterial(water.program, in);
  CHECK(water.program.blend == render::MatBlend::Translucent && w.opacity >= 0.55f && w.opacity <= 0.95f && w.roughness < 0.2f);
  const Compiled holo = compile(makeTemplate(Template::Hologram));
  CHECK(holo.program.blend == render::MatBlend::Additive && holo.program.shading == render::MatShading::Unlit);
  const Compiled dissolve = compile(makeTemplate(Template::Dissolve));
  CHECK(dissolve.program.blend == render::MatBlend::Masked && dissolve.program.params.size() == 2);
  int holes = 0, solid = 0;
  for (int k = 0; k < 200; ++k) {
    in.worldPosition = {static_cast<float>(k) * 0.37f, 0.0f, static_cast<float>(k) * 0.11f};
    in.normal = {0, 1, 0};
    (render::evaluateMaterial(dissolve.program, in).opacity < 0.5f ? holes : solid)++;
  }
  CHECK(holes > 20 && solid > 20);
  // the sprite flash keeps the sprite's own see-through parts
  const Compiled flash = compile(makeTemplate(Template::SpriteFlash));
  in.sample = [](int, glm::vec2) { return glm::vec4{0.2f, 0.4f, 0.6f, 0.0f}; };
  CHECK(near(render::evaluateMaterial(flash.program, in).opacity, 0.0f));
}
