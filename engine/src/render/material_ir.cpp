#include "devibe/render/material_ir.h"

#include <algorithm>
#include <cmath>

namespace devibe::render {

namespace {

constexpr float kPi = 3.14159265358979f;

enum class Arity { Zero, One, Two, Three };

Arity arityOf(MatOp op) {
  switch (op) {
    case MatOp::Constant:
    case MatOp::Parameter:
    case MatOp::TexCoord:
    case MatOp::WorldUV:
    case MatOp::WorldPosition:
    case MatOp::LocalPosition:
    case MatOp::Normal:
    case MatOp::ViewDirection:
    case MatOp::Time:
    case MatOp::ObjectColor: return Arity::Zero;
    case MatOp::Texture:
    case MatOp::ItemTexture:
    case MatOp::Splat:
    case MatOp::Swizzle:
    case MatOp::Neg:
    case MatOp::Abs:
    case MatOp::Floor:
    case MatOp::Ceil:
    case MatOp::Fract:
    case MatOp::Sqrt:
    case MatOp::Sin:
    case MatOp::Cos:
    case MatOp::Saturate:
    case MatOp::OneMinus:
    case MatOp::Normalize:
    case MatOp::Length:
    case MatOp::Noise:
    case MatOp::Checker: return Arity::One;
    case MatOp::Append:
    case MatOp::Add:
    case MatOp::Sub:
    case MatOp::Mul:
    case MatOp::Div:
    case MatOp::Min:
    case MatOp::Max:
    case MatOp::Pow:
    case MatOp::Mod:
    case MatOp::Step:
    case MatOp::Dot:
    case MatOp::Cross:
    case MatOp::Distance:
    case MatOp::Fresnel: return Arity::Two;
    case MatOp::Lerp:
    case MatOp::Clamp:
    case MatOp::SmoothStep: return Arity::Three;
  }
  return Arity::Zero;
}

std::uint32_t hashCell(glm::ivec3 c) {
  std::uint32_t h = static_cast<std::uint32_t>(c.x) * 0x8da6b343u + static_cast<std::uint32_t>(c.y) * 0xd8163841u +
                    static_cast<std::uint32_t>(c.z) * 0xcb1ab31fu;
  h ^= h >> 13;
  h *= 0x5bd1e995u;
  h ^= h >> 15;
  return h;
}

// 24 bits, so the number is the same in a float on the CPU and on the graphics card
float cellValue(glm::ivec3 c) { return static_cast<float>(hashCell(c) >> 8) / 16777216.0f; }

float smoothStep01(float e0, float e1, float x) {
  if (e0 == e1) return x < e0 ? 0.0f : 1.0f;
  const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float glslMod(float x, float y) { return y == 0.0f ? 0.0f : x - y * std::floor(x / y); }

}  // namespace

const char* matTypeName(MatType t) {
  switch (t) {
    case MatType::Float: return "float";
    case MatType::Vec2: return "vec2";
    case MatType::Vec3: return "vec3";
    case MatType::Vec4: return "vec4";
  }
  return "float";
}

const char* matOpName(MatOp op) {
  static const char* const names[] = {"Constant",  "Parameter",   "TexCoord", "WorldUV",     "WorldPosition", "LocalPosition", "Normal", "ViewDirection",
                                      "Time",      "ObjectColor", "Texture",  "ItemTexture", "Splat",         "Swizzle",       "Append", "Neg",
                                      "Abs",       "Floor",       "Ceil",     "Fract",       "Sqrt",          "Sin",           "Cos",    "Saturate",
                                      "OneMinus",  "Normalize",   "Length",   "Add",         "Sub",           "Mul",           "Div",    "Min",
                                      "Max",       "Pow",         "Mod",      "Step",        "Dot",           "Cross",         "Distance", "Lerp",
                                      "Clamp",     "SmoothStep",  "Noise",    "Checker",     "Fresnel"};
  const auto i = static_cast<std::size_t>(op);
  return i < std::size(names) ? names[i] : "?";
}

float materialNoise(glm::vec3 p) {
  const glm::vec3 f = glm::floor(p);
  const glm::ivec3 i{static_cast<int>(f.x), static_cast<int>(f.y), static_cast<int>(f.z)};
  glm::vec3 t = p - f;
  t = t * t * (glm::vec3{3.0f} - 2.0f * t);
  auto v = [&](int x, int y, int z) { return cellValue(i + glm::ivec3{x, y, z}); };
  const float x00 = glm::mix(v(0, 0, 0), v(1, 0, 0), t.x), x10 = glm::mix(v(0, 1, 0), v(1, 1, 0), t.x);
  const float x01 = glm::mix(v(0, 0, 1), v(1, 0, 1), t.x), x11 = glm::mix(v(0, 1, 1), v(1, 1, 1), t.x);
  return glm::mix(glm::mix(x00, x10, t.y), glm::mix(x01, x11, t.y), t.z);
}

float materialChecker(glm::vec2 uv) { return glslMod(std::floor(uv.x) + std::floor(uv.y), 2.0f); }

glm::vec2 materialWorldUV(glm::vec3 p, glm::vec3 normal) {
  const glm::vec3 an = glm::abs(normal);
  if (an.y >= an.x && an.y >= an.z) return {p.x, p.z};
  return an.x >= an.z ? glm::vec2{p.z, p.y} : glm::vec2{p.x, p.y};
}

std::string checkMaterial(const MaterialProgram& program) {
  const int count = static_cast<int>(program.code.size());
  auto fail = [](int i, const MatInstr& in, const char* why) {
    return std::string("step ") + std::to_string(i) + " (" + matOpName(in.op) + "): " + why;
  };
  for (int i = 0; i < count; ++i) {
    const MatInstr& in = program.code[static_cast<std::size_t>(i)];
    const int n = componentCount(in.type);
    if (n < 1 || n > 4) return fail(i, in, "bad result kind");
    const Arity arity = arityOf(in.op);
    auto input = [&](int index) -> const MatInstr* {
      return index >= 0 && index < i ? &program.code[static_cast<std::size_t>(index)] : nullptr;
    };
    const MatInstr* a = input(in.a);
    const MatInstr* b = input(in.b);
    const MatInstr* c = input(in.c);
    if (arity >= Arity::One && !a) return fail(i, in, "input a must be an earlier step");
    if (arity >= Arity::Two && !b) return fail(i, in, "input b must be an earlier step");
    if (arity >= Arity::Three && !c) return fail(i, in, "input c must be an earlier step");
    auto same = [&](const MatInstr* x) { return x->type == in.type; };
    switch (in.op) {
      case MatOp::Constant: break;
      case MatOp::Parameter:
        if (in.index < 0 || in.index >= static_cast<int>(program.params.size())) return fail(i, in, "no such parameter");
        if (program.params[static_cast<std::size_t>(in.index)].type != in.type) return fail(i, in, "kind differs from the parameter's");
        break;
      case MatOp::TexCoord:
      case MatOp::WorldUV:
        if (in.type != MatType::Vec2) return fail(i, in, "gives a vec2");
        break;
      case MatOp::WorldPosition:
      case MatOp::LocalPosition:
      case MatOp::Normal:
      case MatOp::ViewDirection:
        if (in.type != MatType::Vec3) return fail(i, in, "gives a vec3");
        break;
      case MatOp::Time:
        if (in.type != MatType::Float) return fail(i, in, "gives a float");
        break;
      case MatOp::ObjectColor:
        if (in.type != MatType::Vec4) return fail(i, in, "gives a vec4");
        break;
      case MatOp::Texture:
        if (in.type != MatType::Vec4 || a->type != MatType::Vec2) return fail(i, in, "takes a vec2 and gives a vec4");
        if (in.index < 0 || in.index >= static_cast<int>(program.textures.size())) return fail(i, in, "no such texture");
        break;
      case MatOp::ItemTexture:
        if (in.type != MatType::Vec4 || a->type != MatType::Vec2) return fail(i, in, "takes a vec2 and gives a vec4");
        break;
      case MatOp::Splat:
        if (a->type != MatType::Float) return fail(i, in, "takes a float");
        break;
      case MatOp::Swizzle:
        for (int k = 0; k < n; ++k)
          if (in.mask[static_cast<std::size_t>(k)] >= componentCount(a->type)) return fail(i, in, "picks a component the input does not have");
        break;
      case MatOp::Append:
        if (componentCount(a->type) + componentCount(b->type) != n) return fail(i, in, "result must have as many components as both inputs together");
        break;
      case MatOp::Length:
        if (in.type != MatType::Float) return fail(i, in, "gives a float");
        break;
      case MatOp::Dot:
      case MatOp::Distance:
        if (in.type != MatType::Float || a->type != b->type) return fail(i, in, "takes two of the same kind and gives a float");
        break;
      case MatOp::Cross:
        if (in.type != MatType::Vec3 || a->type != MatType::Vec3 || b->type != MatType::Vec3) return fail(i, in, "takes and gives vec3");
        break;
      case MatOp::Noise:
        if (in.type != MatType::Float || (a->type != MatType::Vec2 && a->type != MatType::Vec3)) return fail(i, in, "takes a vec2 or vec3 and gives a float");
        break;
      case MatOp::Checker:
        if (in.type != MatType::Float || a->type != MatType::Vec2) return fail(i, in, "takes a vec2 and gives a float");
        break;
      case MatOp::Fresnel:
        if (in.type != MatType::Float || a->type != MatType::Float || b->type != MatType::Float) return fail(i, in, "takes and gives floats");
        break;
      default:
        if (arity >= Arity::One && !same(a)) return fail(i, in, "input a must be of the result's kind");
        if (arity >= Arity::Two && !same(b)) return fail(i, in, "input b must be of the result's kind");
        if (arity >= Arity::Three && !same(c)) return fail(i, in, "input c must be of the result's kind");
        break;
    }
  }
  auto output = [&](int index, MatType want, const char* name) -> std::string {
    if (index < 0) return {};
    if (index >= count) return std::string("output ") + name + ": no such step";
    if (program.code[static_cast<std::size_t>(index)].type != want) return std::string("output ") + name + ": must be a " + matTypeName(want);
    return {};
  };
  for (const std::string& e : {output(program.baseColor, MatType::Vec3, "baseColor"), output(program.metallic, MatType::Float, "metallic"),
                               output(program.specular, MatType::Float, "specular"), output(program.roughness, MatType::Float, "roughness"),
                               output(program.emissive, MatType::Vec3, "emissive"), output(program.opacity, MatType::Float, "opacity")})
    if (!e.empty()) return e;
  return {};
}

namespace {

// Runs the steps up to and including `last`; r[i] is the result of step i.
void run(const MaterialProgram& p, const MatInputs& in, int last, std::vector<glm::vec4>& r) {
  r.assign(p.code.size(), glm::vec4{0.0f});
  const glm::vec3 n = glm::dot(in.normal, in.normal) > 1e-12f ? glm::normalize(in.normal) : glm::vec3{0.0f, 1.0f, 0.0f};
  const glm::vec3 view = glm::dot(in.viewDirection, in.viewDirection) > 1e-12f ? glm::normalize(in.viewDirection) : n;
  for (int i = 0; i <= last && i < static_cast<int>(p.code.size()); ++i) {
    const MatInstr& s = p.code[static_cast<std::size_t>(i)];
    const int count = componentCount(s.type);
    const glm::vec4 a = s.a >= 0 ? r[static_cast<std::size_t>(s.a)] : glm::vec4{0.0f};
    const glm::vec4 b = s.b >= 0 ? r[static_cast<std::size_t>(s.b)] : glm::vec4{0.0f};
    const glm::vec4 c = s.c >= 0 ? r[static_cast<std::size_t>(s.c)] : glm::vec4{0.0f};
    const int na = s.a >= 0 ? componentCount(p.code[static_cast<std::size_t>(s.a)].type) : 0;
    glm::vec4 o{0.0f};
    auto each1 = [&](float (*f)(float)) {
      for (int k = 0; k < count; ++k) o[k] = f(a[k]);
    };
    auto each2 = [&](float (*f)(float, float)) {
      for (int k = 0; k < count; ++k) o[k] = f(a[k], b[k]);
    };
    auto lengthOf = [&](glm::vec4 v, int comps) {
      float sum = 0.0f;
      for (int k = 0; k < comps; ++k) sum += v[k] * v[k];
      return std::sqrt(sum);
    };
    switch (s.op) {
      case MatOp::Constant: o = s.value; break;
      case MatOp::Parameter: {
        const auto index = static_cast<std::size_t>(s.index);
        o = index < in.params.size() ? in.params[index] : p.params[index].value;
        break;
      }
      case MatOp::TexCoord: o = {in.uv, 0.0f, 0.0f}; break;
      case MatOp::WorldUV: o = {materialWorldUV(in.worldPosition, n), 0.0f, 0.0f}; break;
      case MatOp::WorldPosition: o = {in.worldPosition, 0.0f}; break;
      case MatOp::LocalPosition: o = {in.localPosition, 0.0f}; break;
      case MatOp::Normal: o = {n, 0.0f}; break;
      case MatOp::ViewDirection: o = {view, 0.0f}; break;
      case MatOp::Time: o.x = in.time; break;
      case MatOp::ObjectColor: o = in.objectColor; break;
      case MatOp::Texture: o = in.sample ? in.sample(s.index, glm::vec2{a}) : glm::vec4{0.5f, 0.5f, 0.5f, 1.0f}; break;
      case MatOp::ItemTexture: o = in.sample ? in.sample(-1, glm::vec2{a}) : glm::vec4{1.0f}; break;
      case MatOp::Splat: o = glm::vec4{a.x}; break;
      case MatOp::Swizzle:
        for (int k = 0; k < count; ++k) o[k] = a[s.mask[static_cast<std::size_t>(k)]];
        break;
      case MatOp::Append:
        for (int k = 0; k < na; ++k) o[k] = a[k];
        for (int k = na; k < count; ++k) o[k] = b[k - na];
        break;
      case MatOp::Neg: each1([](float x) { return -x; }); break;
      case MatOp::Abs: each1([](float x) { return std::abs(x); }); break;
      case MatOp::Floor: each1([](float x) { return std::floor(x); }); break;
      case MatOp::Ceil: each1([](float x) { return std::ceil(x); }); break;
      case MatOp::Fract: each1([](float x) { return x - std::floor(x); }); break;
      case MatOp::Sqrt: each1([](float x) { return std::sqrt(std::max(x, 0.0f)); }); break;
      case MatOp::Sin: each1([](float x) { return std::sin(x); }); break;
      case MatOp::Cos: each1([](float x) { return std::cos(x); }); break;
      case MatOp::Saturate: each1([](float x) { return std::clamp(x, 0.0f, 1.0f); }); break;
      case MatOp::OneMinus: each1([](float x) { return 1.0f - x; }); break;
      case MatOp::Normalize: {
        const float len = lengthOf(a, count);
        for (int k = 0; k < count; ++k) o[k] = len > 1e-12f ? a[k] / len : 0.0f;
        break;
      }
      case MatOp::Length: o.x = lengthOf(a, na); break;
      case MatOp::Add: each2([](float x, float y) { return x + y; }); break;
      case MatOp::Sub: each2([](float x, float y) { return x - y; }); break;
      case MatOp::Mul: each2([](float x, float y) { return x * y; }); break;
      case MatOp::Div: each2([](float x, float y) { return y == 0.0f ? 0.0f : x / y; }); break;
      case MatOp::Min: each2([](float x, float y) { return std::min(x, y); }); break;
      case MatOp::Max: each2([](float x, float y) { return std::max(x, y); }); break;
      // (zero or less to any power is 0 - also to a negative one, where the math would say infinity)
      case MatOp::Pow: each2([](float x, float y) { return x <= 0.0f ? (y == 0.0f ? 1.0f : 0.0f) : std::pow(x, y); }); break;
      case MatOp::Mod: each2(glslMod); break;
      case MatOp::Step: each2([](float edge, float x) { return x < edge ? 0.0f : 1.0f; }); break;
      case MatOp::Dot:
        for (int k = 0; k < na; ++k) o.x += a[k] * b[k];
        break;
      case MatOp::Cross: o = {glm::cross(glm::vec3{a}, glm::vec3{b}), 0.0f}; break;
      case MatOp::Distance: o.x = lengthOf(a - b, na); break;
      case MatOp::Lerp:
        for (int k = 0; k < count; ++k) o[k] = a[k] + (b[k] - a[k]) * c[k];
        break;
      case MatOp::Clamp:
        for (int k = 0; k < count; ++k) o[k] = std::min(std::max(a[k], b[k]), c[k]);
        break;
      case MatOp::SmoothStep:
        for (int k = 0; k < count; ++k) o[k] = smoothStep01(a[k], b[k], c[k]);
        break;
      case MatOp::Noise: o.x = materialNoise(na == 2 ? glm::vec3{a.x, a.y, 0.0f} : glm::vec3{a}); break;
      case MatOp::Checker: o.x = materialChecker(glm::vec2{a}); break;
      case MatOp::Fresnel: {
        const float facing = std::clamp(glm::dot(n, view), 0.0f, 1.0f);
        o.x = b.x + (1.0f - b.x) * std::pow(1.0f - facing, std::max(a.x, 0.0f));
        break;
      }
    }
    for (int k = count; k < 4; ++k) o[k] = 0.0f;
    r[static_cast<std::size_t>(i)] = o;
  }
}

}  // namespace

glm::vec4 evaluateMaterialStep(const MaterialProgram& program, const MatInputs& in, int step) {
  if (step < 0 || step >= static_cast<int>(program.code.size()) || !checkMaterial(program).empty()) return glm::vec4{0.0f};
  std::vector<glm::vec4> r;
  run(program, in, step, r);
  return r[static_cast<std::size_t>(step)];
}

MatSurface evaluateMaterial(const MaterialProgram& program, const MatInputs& in) {
  MatSurface s;
  if (!checkMaterial(program).empty()) return s;
  std::vector<glm::vec4> r;
  run(program, in, static_cast<int>(program.code.size()) - 1, r);
  auto at = [&](int index) { return r[static_cast<std::size_t>(index)]; };
  if (program.baseColor >= 0) s.baseColor = glm::max(glm::vec3{at(program.baseColor)}, glm::vec3{0.0f});
  if (program.metallic >= 0) s.metallic = std::clamp(at(program.metallic).x, 0.0f, 1.0f);
  if (program.specular >= 0) s.specular = std::clamp(at(program.specular).x, 0.0f, 1.0f);
  if (program.roughness >= 0) s.roughness = std::clamp(at(program.roughness).x, 0.0f, 1.0f);
  if (program.emissive >= 0) s.emissive = glm::max(glm::vec3{at(program.emissive)}, glm::vec3{0.0f});
  if (program.opacity >= 0) s.opacity = std::clamp(at(program.opacity).x, 0.0f, 1.0f);
  return s;
}

glm::vec3 shadeSurface(const MatSurface& s, glm::vec3 n, glm::vec3 v, glm::vec3 l, glm::vec3 radiance) {
  const float nl = glm::dot(n, l);
  if (nl <= 0.0f) return glm::vec3{0.0f};
  const float nv = std::max(glm::dot(n, v), 1e-4f);
  const glm::vec3 h = glm::normalize(v + l);
  const float nh = std::max(glm::dot(n, h), 0.0f), vh = std::max(glm::dot(v, h), 0.0f);
  const float rough = std::clamp(s.roughness, 0.04f, 1.0f);
  const float a = rough * rough, a2 = a * a;
  // GGX: how many of the tiny mirror faces point half way between the eye and the light
  const float d = nh * nh * (a2 - 1.0f) + 1.0f;
  const float D = a2 / (kPi * d * d);
  // how many of them are hidden by their neighbors (Smith, Schlick's form)
  const float k = a * 0.5f;
  const float vis = 1.0f / (4.0f * (nl * (1.0f - k) + k) * (nv * (1.0f - k) + k));
  // Fresnel: every surface mirrors more at a flat angle. Metals mirror in their own color.
  const glm::vec3 f0 = glm::mix(glm::vec3{0.08f * s.specular}, s.baseColor, s.metallic);
  const glm::vec3 F = f0 + (glm::vec3{1.0f} - f0) * std::pow(1.0f - vh, 5.0f);
  const glm::vec3 diffuse = s.baseColor * (1.0f - s.metallic) / kPi;
  return (diffuse + F * (D * vis)) * radiance * nl;
}

}  // namespace devibe::render
