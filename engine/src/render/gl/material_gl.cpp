#include "material_gl.h"

#include <cstdio>

namespace devibe::render {

namespace {

std::string num(float f) {
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.9g", static_cast<double>(f));
  std::string s = buf;
  if (s.find_first_of(".en") == std::string::npos) s += ".0";  // "2" is an int in GLSL; "inf" / "nan" stay as they are
  if (s.find("inf") != std::string::npos || s.find("nan") != std::string::npos) s = "0.0";
  return s;
}

std::string constant(glm::vec4 v, MatType type) {
  const int n = componentCount(type);
  if (n == 1) return num(v.x);
  std::string s = std::string(matTypeName(type)) + "(";
  for (int i = 0; i < n; ++i) s += (i ? ", " : "") + num(v[i]);
  return s + ")";
}

std::string reg(int index) { return "r" + std::to_string(index); }

// The helpers every material shader has: the same patterns and the same careful arithmetic
// (nothing divides by zero) as evaluateMaterial() on the CPU.
const char* const kHelpers = R"(
uint mhash(ivec3 c) {
  uint h = uint(c.x) * 0x8da6b343u + uint(c.y) * 0xd8163841u + uint(c.z) * 0xcb1ab31fu;
  h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
  return h;
}
float mcell(ivec3 c) { return float(mhash(c) >> 8) / 16777216.0; }
float mnoise(vec3 p) {
  vec3 f = floor(p);
  ivec3 i = ivec3(f);
  vec3 t = p - f;
  t = t * t * (3.0 - 2.0 * t);
  float x00 = mix(mcell(i), mcell(i + ivec3(1, 0, 0)), t.x), x10 = mix(mcell(i + ivec3(0, 1, 0)), mcell(i + ivec3(1, 1, 0)), t.x);
  float x01 = mix(mcell(i + ivec3(0, 0, 1)), mcell(i + ivec3(1, 0, 1)), t.x), x11 = mix(mcell(i + ivec3(0, 1, 1)), mcell(i + ivec3(1, 1, 1)), t.x);
  return mix(mix(x00, x10, t.y), mix(x01, x11, t.y), t.z);
}
float mdiv(float a, float b) { return b == 0.0 ? 0.0 : a / b; }
float mmod(float a, float b) { return b == 0.0 ? 0.0 : a - b * floor(a / b); }
float msmooth(float e0, float e1, float x) {
  if (e0 == e1) return x < e0 ? 0.0 : 1.0;
  float t = clamp((x - e0) / (e1 - e0), 0.0, 1.0);
  return t * t * (3.0 - 2.0 * t);
}
float mnormalize(float a) { return abs(a) > 1e-12 ? a / abs(a) : 0.0; }
float mpow(float a, float b) { return a <= 0.0 ? (b == 0.0 ? 1.0 : 0.0) : pow(a, b); }
float mchecker(vec2 uv) { return mmod(floor(uv.x) + floor(uv.y), 2.0); }
vec2 mworlduv(vec3 p, vec3 n) {
  vec3 an = abs(n);
  return (an.y >= an.x && an.y >= an.z) ? p.xz : (an.x >= an.z ? p.zy : p.xy);
}
)";

// The same helpers for vec2 / vec3 / vec4, component by component.
std::string vectorHelpers() {
  std::string out;
  for (const char* t : {"vec2", "vec3", "vec4"}) {
    const std::string T = t;
    out += T + " mdiv(" + T + " a, " + T + " b) { " + T + " z = " + T + "(equal(b, " + T + "(0.0))); return (a / (b + z)) * (1.0 - z); }\n";
    out += T + " mmod(" + T + " a, " + T + " b) { " + T + " z = " + T + "(equal(b, " + T + "(0.0))); return (a - b * floor(a / (b + z))) * (1.0 - z); }\n";
    out += T + " msmooth(" + T + " e0, " + T + " e1, " + T + " x) { " + T + " d = e1 - e0; " + T + " z = " + T + "(equal(d, " + T +
           "(0.0))); " + T + " t = clamp((x - e0) / (d + z), 0.0, 1.0); return mix(t * t * (3.0 - 2.0 * t), step(e0, x), z); }\n";
    out += T + " mnormalize(" + T + " a) { float l = length(a); return l > 1e-12 ? a / l : " + T + "(0.0); }\n";
    out += T + " mpow(" + T + " a, " + T + " b) { " + T + " p = " + T + "(greaterThan(a, " + T + "(0.0))); " + T + " z = " + T + "(equal(b, " + T +
           "(0.0))); return mix(z, pow(mix(" + T + "(1.0), a, p), b), p); }\n";
  }
  return out;
}

std::string uniformsOf(const MaterialProgram& p) {
  std::string out = "uniform float uTime;\nuniform float uOpacityClip;\nuniform sampler2D uItemTex;\n";
  if (!p.params.empty()) out += "uniform vec4 uParams[" + std::to_string(p.params.size()) + "];\n";
  for (std::size_t i = 0; i < p.textures.size(); ++i) out += "uniform sampler2D uTex" + std::to_string(i) + ";\n";
  return out;
}

// What the steps read from the mesh and the frame, by the names the surrounding shader gives them.
struct Sources {
  const char* uv;
  const char* worldPosition;
  const char* localPosition;
  const char* normal;
  const char* view;
  const char* objectColor;
};

// The steps as GLSL statements ("  vec3 r4 = r2 * r3;").
std::string stepsOf(const MaterialProgram& p, const Sources& src) {
  static const char* const kComponent = "xyzw";
  std::string out;
  for (std::size_t i = 0; i < p.code.size(); ++i) {
    const MatInstr& s = p.code[i];
    const std::string T = matTypeName(s.type);
    const std::string a = s.a >= 0 ? reg(s.a) : std::string{}, b = s.b >= 0 ? reg(s.b) : std::string{}, c = s.c >= 0 ? reg(s.c) : std::string{};
    const MatType ta = s.a >= 0 ? p.code[static_cast<std::size_t>(s.a)].type : MatType::Float;
    std::string e;
    switch (s.op) {
      case MatOp::Constant: e = constant(s.value, s.type); break;
      case MatOp::Parameter: {
        e = "uParams[" + std::to_string(s.index) + "]";
        e += s.type == MatType::Float ? ".x" : s.type == MatType::Vec2 ? ".xy" : s.type == MatType::Vec3 ? ".xyz" : "";
        break;
      }
      case MatOp::TexCoord: e = src.uv; break;
      case MatOp::WorldUV: e = std::string("mworlduv(") + src.worldPosition + ", " + src.normal + ")"; break;
      case MatOp::WorldPosition: e = src.worldPosition; break;
      case MatOp::LocalPosition: e = src.localPosition; break;
      case MatOp::Normal: e = src.normal; break;
      case MatOp::ViewDirection: e = src.view; break;
      case MatOp::Time: e = "uTime"; break;
      case MatOp::ObjectColor: e = src.objectColor; break;
      case MatOp::Texture: e = "texture(uTex" + std::to_string(s.index) + ", " + a + ")"; break;
      case MatOp::ItemTexture: e = "texture(uItemTex, " + a + ")"; break;
      case MatOp::Splat: e = T + "(" + a + ")"; break;
      case MatOp::Swizzle:
        if (ta == MatType::Float) {
          e = T + "(" + a + ")";  // (a float has no components to pick in GLSL 3.30)
        } else {
          e = a + ".";
          for (int k = 0; k < componentCount(s.type); ++k) e += kComponent[s.mask[static_cast<std::size_t>(k)] & 3];
        }
        break;
      case MatOp::Append: e = T + "(" + a + ", " + b + ")"; break;
      case MatOp::Neg: e = "-" + a; break;
      case MatOp::Abs: e = "abs(" + a + ")"; break;
      case MatOp::Floor: e = "floor(" + a + ")"; break;
      case MatOp::Ceil: e = "ceil(" + a + ")"; break;
      case MatOp::Fract: e = a + " - floor(" + a + ")"; break;
      case MatOp::Sqrt: e = "sqrt(max(" + a + ", 0.0))"; break;
      case MatOp::Sin: e = "sin(" + a + ")"; break;
      case MatOp::Cos: e = "cos(" + a + ")"; break;
      case MatOp::Saturate: e = "clamp(" + a + ", 0.0, 1.0)"; break;
      case MatOp::OneMinus: e = "1.0 - " + a; break;
      case MatOp::Normalize: e = "mnormalize(" + a + ")"; break;
      case MatOp::Length: e = "length(" + a + ")"; break;
      case MatOp::Add: e = a + " + " + b; break;
      case MatOp::Sub: e = a + " - " + b; break;
      case MatOp::Mul: e = a + " * " + b; break;
      case MatOp::Div: e = "mdiv(" + a + ", " + b + ")"; break;
      case MatOp::Min: e = "min(" + a + ", " + b + ")"; break;
      case MatOp::Max: e = "max(" + a + ", " + b + ")"; break;
      case MatOp::Pow: e = "mpow(" + a + ", " + b + ")"; break;
      case MatOp::Mod: e = "mmod(" + a + ", " + b + ")"; break;
      case MatOp::Step: e = "step(" + a + ", " + b + ")"; break;
      case MatOp::Dot: e = "dot(" + a + ", " + b + ")"; break;
      case MatOp::Cross: e = "cross(" + a + ", " + b + ")"; break;
      case MatOp::Distance: e = "distance(" + a + ", " + b + ")"; break;
      case MatOp::Lerp: e = "mix(" + a + ", " + b + ", " + c + ")"; break;
      case MatOp::Clamp: e = "min(max(" + a + ", " + b + "), " + c + ")"; break;
      case MatOp::SmoothStep: e = "msmooth(" + a + ", " + b + ", " + c + ")"; break;
      case MatOp::Noise: e = ta == MatType::Vec2 ? "mnoise(vec3(" + a + ", 0.0))" : "mnoise(" + a + ")"; break;
      case MatOp::Checker: e = "mchecker(" + a + ")"; break;
      case MatOp::Fresnel:
        e = b + " + (1.0 - " + b + ") * pow(max(1.0 - clamp(dot(" + src.normal + ", " + src.view + "), 0.0, 1.0), 1e-6), max(" + a + ", 0.0))";
        break;
    }
    out += "  " + T + " " + reg(static_cast<int>(i)) + " = " + e + ";\n";
  }
  return out;
}

// The outputs as local variables with Unreal's names, limited to what makes sense.
std::string outputsOf(const MaterialProgram& p) {
  const MatSurface d;  // the defaults
  auto value = [](int step, const std::string& fallback) { return step >= 0 ? reg(step) : fallback; };
  std::string out;
  out += "  vec3 baseColor = max(" + value(p.baseColor, constant({d.baseColor, 0.0f}, MatType::Vec3)) + ", vec3(0.0));\n";
  out += "  float metallic = clamp(" + value(p.metallic, num(d.metallic)) + ", 0.0, 1.0);\n";
  out += "  float specular = clamp(" + value(p.specular, num(d.specular)) + ", 0.0, 1.0);\n";
  out += "  float roughness = clamp(" + value(p.roughness, num(d.roughness)) + ", 0.0, 1.0);\n";
  out += "  vec3 emissive = max(" + value(p.emissive, constant({d.emissive, 0.0f}, MatType::Vec3)) + ", vec3(0.0));\n";
  out += "  float opacity = clamp(" + value(p.opacity, num(d.opacity)) + ", 0.0, 1.0);\n";
  return out;
}

}  // namespace

const char* const kSunShadowGlsl = R"(
uniform sampler2DShadow uShadowMap;
uniform mat4 uShadowMatrix;  // world -> the shadow map (x, y and depth in 0..1)
uniform vec4 uShadowParams;  // strength (0: no shadows), one texel (1 / size), softness in texels, meters per texel
// How much of the sun's light arrives at p: 1 in the light, 1 - strength inside a shadow.
// n: the surface normal; the spot is pushed a little along it, so a surface does not shade itself.
float sunShadow(vec3 p, vec3 n) {
  if (uShadowParams.x <= 0.0) return 1.0;
  vec3 c = (uShadowMatrix * vec4(p + n * (uShadowParams.w * 1.5), 1.0)).xyz;
  if (c.x <= 0.0 || c.x >= 1.0 || c.y <= 0.0 || c.y >= 1.0 || c.z >= 1.0) return 1.0;
  float r = uShadowParams.y * max(uShadowParams.z, 0.05);
  float z = c.z - 0.0004;
  float lit = 0.0;
  for (int y = -1; y <= 1; ++y)
    for (int x = -1; x <= 1; ++x) lit += texture(uShadowMap, vec3(c.xy + vec2(float(x), float(y)) * r, z));
  lit /= 9.0;
  vec2 e = abs(c.xy * 2.0 - 1.0);
  lit = mix(lit, 1.0, smoothstep(0.8, 1.0, max(e.x, e.y)));  // shadows fade out toward the edge of their area
  return 1.0 - uShadowParams.x * (1.0 - lit);
}
)";

std::string materialSceneFragment(const MaterialProgram& p) {
  std::string s = R"(#version 330 core
in vec2 vUV;
in float vDepth;
in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vLocal;
in vec3 vLocalNormal;
uniform vec4 uTint;
uniform vec3 uFogColor;
uniform vec3 uSun;        // sun color x intensity
uniform vec3 uSunDir;     // toward the sun
uniform vec3 uSky;        // ambient from above
uniform vec3 uGround;     // ambient from below
const int kMaxLights = 16;
uniform int uLightCount;
uniform vec3 uLightPos[kMaxLights];
uniform vec3 uLightColor[kMaxLights];
uniform vec3 uLightDir[kMaxLights];
uniform vec4 uLightParams[kMaxLights];  // range, cos inner, cos outer, spot (1) or point (0)
uniform vec3 uEye;
uniform int uShowUnlit;   // 1: no lights at all, base color + emissive as they are (tests, flat previews)
out vec4 oColor;
)";
  s += uniformsOf(p);
  s += kSunShadowGlsl;
  s += kHelpers;
  s += vectorHelpers();
  s += R"(
const float kPi = 3.14159265358979;

// Light leaving toward V when light of `radiance` arrives from L: GGX highlights + Lambert color
// (render::shadeSurface on the CPU is the same).
vec3 shade(vec3 base, float metallic, float specular, float rough, vec3 N, vec3 V, vec3 L, vec3 radiance) {
  float nl = dot(N, L);
  if (nl <= 0.0) return vec3(0.0);
  float nv = max(dot(N, V), 1e-4);
  vec3 H = normalize(V + L);
  float nh = max(dot(N, H), 0.0), vh = max(dot(V, H), 0.0);
  float a = rough * rough, a2 = a * a;
  float d = nh * nh * (a2 - 1.0) + 1.0;
  float D = a2 / (kPi * d * d);
  float k = a * 0.5;
  float vis = 1.0 / (4.0 * (nl * (1.0 - k) + k) * (nv * (1.0 - k) + k));
  vec3 f0 = mix(vec3(0.08 * specular), base, metallic);
  vec3 F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
  return (base * (1.0 - metallic) / kPi + F * (D * vis)) * radiance * nl;
}

// How much of the surroundings a surface mirrors, by roughness and angle (Karis' fit).
vec3 mirrorAmount(vec3 f0, float rough, float nv) {
  const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
  const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
  vec4 r = rough * c0 + c1;
  float a004 = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
  vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
  return f0 * ab.x + ab.y;
}

void main() {
  vec3 N = normalize(vNormal);
  vec3 V = normalize(uEye - vWorldPos);
  if (dot(N, V) < 0.0) N = -N;  // the back of a sheet is lit like its front
)";
  s += stepsOf(p, {"vUV", "vWorldPos", "vLocal", "N", "V", "uTint"});
  s += outputsOf(p);
  // The object's own color does not tint a material by itself (the "object color" node gives it
  // to graphs that want it); its alpha fades see-through materials.
  s += "  opacity *= uTint.a;\n";
  if (p.blend == MatBlend::Masked) s += "  if (opacity < uOpacityClip) discard;\n";
  s += "  vec3 color = emissive;\n";
  if (p.shading == MatShading::Unlit) {
    s += "  color += baseColor;\n";
  } else {
    s += R"(  if (uShowUnlit == 1) {
    color += baseColor;
  } else {
    float rough = clamp(roughness, 0.04, 1.0);
    // the sun: as strong as in the engine's simple lit drawing (0.42 of its color, straight on)
    color += shade(baseColor, metallic, specular, rough, N, V, uSunDir, uSun * (0.42 * kPi)) * sunShadow(vWorldPos, N);
    for (int i = 0; i < uLightCount; ++i) {
      vec3 toLight = uLightPos[i] - vWorldPos;
      float d = length(toLight);
      vec4 prm = uLightParams[i];
      if (d >= prm.x) continue;
      vec3 L = toLight / max(d, 1e-4);
      float f = 1.0 - (d * d) / (prm.x * prm.x);
      float atten = f * f;
      if (prm.w > 0.5) atten *= smoothstep(prm.z, prm.y, dot(-L, uLightDir[i]));
      color += shade(baseColor, metallic, specular, rough, N, V, L, uLightColor[i] * (atten * kPi));
    }
    // the sky and the ground: their color on the surface, and a soft mirror image of them
    vec3 ambient = mix(uGround, uSky, 0.5 + 0.5 * N.y) * (0.50 + 0.10 * N.y);
    color += baseColor * (1.0 - metallic) * ambient;
    vec3 f0 = mix(vec3(0.08 * specular), baseColor, metallic);
    vec3 R = reflect(-V, N);
    vec3 surroundings = mix(uGround, uSky, smoothstep(-rough, rough, R.y)) * 0.6;
    color += surroundings * mirrorAmount(f0, rough, max(dot(N, V), 0.0));
  }
)";
  }
  s += R"(  // gentle distance haze so far things fade into the sky
  float fog = clamp((vDepth - 22.0) / 40.0, 0.0, 0.6);
  color = mix(color, uFogColor, uShowUnlit == 1 ? 0.0 : fog);
)";
  s += p.blend == MatBlend::Translucent || p.blend == MatBlend::Additive ? "  oColor = vec4(color, opacity);\n" : "  oColor = vec4(color, 1.0);\n";
  s += "}\n";
  return s;
}

std::string materialCanvasFragment(const MaterialProgram& p) {
  std::string s = R"(#version 330 core
in vec2 vUV;
in vec4 vColor;
uniform vec2 uScreen;
uniform mat3 uToCanvas;  // window pixels (y down) -> canvas units
out vec4 fragColor;
)";
  s += uniformsOf(p);
  s += kHelpers;
  s += vectorHelpers();
  s += R"(
void main() {
  // on the canvas "the world" is the canvas itself, seen straight on: 64 canvas units are one meter
  vec2 canvas = (uToCanvas * vec3(gl_FragCoord.x, uScreen.y - gl_FragCoord.y, 1.0)).xy;
  vec3 P = vec3(canvas / 64.0, 0.0);
  vec3 L = vec3(vUV, 0.0);
  vec3 N = vec3(0.0, 0.0, 1.0);
  vec3 V = vec3(0.0, 0.0, 1.0);
)";
  s += stepsOf(p, {"vUV", "P", "L", "N", "V", "vColor"});
  s += outputsOf(p);
  if (p.blend == MatBlend::Masked) s += "  if (opacity < uOpacityClip) discard;\n";
  // (the item's own color is the "object color" node; only its alpha is applied by itself, so fading still works)
  s += "  vec3 color = baseColor + emissive;\n";
  s += p.blend == MatBlend::Opaque || p.blend == MatBlend::Masked ? "  fragColor = vec4(color, vColor.a);\n" : "  fragColor = vec4(color, opacity * vColor.a);\n";
  s += "}\n";
  return s;
}

}  // namespace devibe::render
