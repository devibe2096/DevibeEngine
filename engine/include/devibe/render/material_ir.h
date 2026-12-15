#pragma once
// A material as a small program: what the surface of a thing looks like at one point.
//
// A node graph made in the material editor (the material module) is turned into this list of
// simple steps. Each step has one result of a known kind (a number or a vector of 2, 3 or 4) and
// takes the results of earlier steps. The render backend turns the list into its own shader
// language (GLSL in the OpenGL backend); evaluate() below runs the same list on the CPU, which
// is what tests compare the graphics card against.
//
// At the end a material gives the values of Unreal's main material node: base color, metallic,
// specular, roughness, emissive color and opacity. The renderer lights them (physically based).

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace devibe::render {

struct MaterialHandle {
  std::uint32_t id = 0;
  bool valid() const { return id != 0; }
  bool operator==(const MaterialHandle&) const = default;
};

enum class MatType : std::uint8_t { Float = 1, Vec2 = 2, Vec3 = 3, Vec4 = 4 };
inline int componentCount(MatType t) { return static_cast<int>(t); }
const char* matTypeName(MatType t);  // "float", "vec2", "vec3", "vec4"

enum class MatOp : std::uint8_t {
  // values
  Constant,   // value
  Parameter,  // params[index]: a value that can be changed without making the shader again
  // what the mesh and the frame give
  TexCoord,       // vec2: the mesh's UV
  WorldUV,        // vec2: a flat projection in world space, 1 per meter (what prototype blocks use)
  WorldPosition,  // vec3
  LocalPosition,  // vec3: in the object's own space
  Normal,         // vec3: the surface direction in the world
  ViewDirection,  // vec3: from the surface toward the camera
  Time,           // float: seconds
  ObjectColor,    // vec4: the color set on the object (its "color" property)
  // pictures
  Texture,      // vec4: textures[index] at uv = a (vec2)
  ItemTexture,  // vec4: the thing's own picture (a sprite's image) at uv = a (vec2); white when it has none
  // shaping vectors
  Splat,    // a (float) -> every component of the result
  Swizzle,  // picks components of a: result[i] = a[mask[i]]
  Append,   // the components of a, then those of b
  // one input, component by component (Length gives a float)
  Neg, Abs, Floor, Ceil, Fract, Sqrt, Sin, Cos, Saturate, OneMinus, Normalize, Length,
  // two inputs of the same kind (Dot and Distance give a float, Cross takes vec3)
  Add, Sub, Mul, Div, Min, Max, Pow, Mod, Step, Dot, Cross, Distance,
  // three inputs of the same kind
  Lerp,        // a .. b by c
  Clamp,       // a between b and c
  SmoothStep,  // 0 .. 1 as c goes from a to b
  // patterns
  Noise,    // float 0..1: smooth noise at a (vec2 or vec3)
  Checker,  // float 0 or 1: a checkerboard over a (vec2), one square per unit
  Fresnel,  // float: b + (1 - b) * (1 - N.V)^a, more toward the edges of round things
};
const char* matOpName(MatOp op);

struct MatInstr {
  MatOp op = MatOp::Constant;
  MatType type = MatType::Float;         // the result's kind
  int a = -1, b = -1, c = -1;            // inputs: indices of earlier steps
  glm::vec4 value{0.0f};                 // Constant
  std::array<std::uint8_t, 4> mask{0, 1, 2, 3};  // Swizzle
  int index = 0;                         // Parameter / Texture: which one
  bool operator==(const MatInstr&) const = default;
};

struct MatParam {
  std::string name;
  MatType type = MatType::Float;
  glm::vec4 value{0.0f};
  bool operator==(const MatParam&) const = default;
};

// How the result is put over what is behind it (Unreal's Blend Mode).
enum class MatBlend : std::uint8_t {
  Opaque,       // solid
  Masked,       // solid, with holes where opacity is under the clip value
  Translucent,  // see-through by opacity
  Additive,     // adds its light to what is behind (glows)
};
// Unreal's Shading Model, the two that matter here.
enum class MatShading : std::uint8_t { Lit, Unlit };

struct MaterialProgram {
  std::vector<MatInstr> code;
  std::vector<MatParam> params;
  std::vector<std::string> textures;  // files, as written in the graph (the caller loads them)
  // The step that gives each output (-1: the default below).
  int baseColor = -1;  // vec3
  int metallic = -1;   // float
  int specular = -1;   // float
  int roughness = -1;  // float
  int emissive = -1;   // vec3
  int opacity = -1;    // float
  MatBlend blend = MatBlend::Opaque;
  MatShading shading = MatShading::Lit;
  float opacityClip = 0.3333f;  // Masked: holes below this
  bool operator==(const MaterialProgram&) const = default;
};

// What a material gives for one point (the defaults are those of an empty graph).
struct MatSurface {
  glm::vec3 baseColor{0.8f};
  float metallic = 0.0f;
  float specular = 0.5f;
  float roughness = 0.5f;
  glm::vec3 emissive{0.0f};
  float opacity = 1.0f;
};

// The point a material is asked about.
struct MatInputs {
  glm::vec2 uv{0.0f};
  glm::vec3 worldPosition{0.0f};
  glm::vec3 localPosition{0.0f};
  glm::vec3 normal{0.0f, 1.0f, 0.0f};
  glm::vec3 viewDirection{0.0f, 0.0f, 1.0f};
  float time = 0.0f;
  glm::vec4 objectColor{1.0f};
  // textures on the CPU (tests): slot, uv -> color (slot -1: the thing's own picture). Not set:
  // middle gray, and white for the thing's own picture.
  std::function<glm::vec4(int, glm::vec2)> sample;
  // other values for the parameters (same order as MaterialProgram::params); empty = their defaults
  std::vector<glm::vec4> params;
};

// Empty when the program is well formed; else what is wrong (for people).
std::string checkMaterial(const MaterialProgram& program);
// Runs the program on the CPU. A program that is not well formed gives the defaults.
MatSurface evaluateMaterial(const MaterialProgram& program, const MatInputs& in);
// The result of one step (all four numbers; the unused ones are 0), for tests and previews of a pin.
glm::vec4 evaluateMaterialStep(const MaterialProgram& program, const MatInputs& in, int step);

// The patterns, as the shaders compute them too.
float materialNoise(glm::vec3 p);       // 0..1, smooth, the same value at the same place
float materialChecker(glm::vec2 uv);    // 0 or 1
glm::vec2 materialWorldUV(glm::vec3 worldPosition, glm::vec3 normal);

// ---- lighting a surface (what the shader does, for one light; tests check its properties) ----
// Light that leaves toward `view` when light of `radiance` arrives from `light` (both unit
// vectors pointing away from the surface): GGX highlights and Lambert color, like Unreal's
// default lit shading. Never negative; nothing when the light is behind the surface.
glm::vec3 shadeSurface(const MatSurface& s, glm::vec3 normal, glm::vec3 view, glm::vec3 light, glm::vec3 radiance);

}  // namespace devibe::render
