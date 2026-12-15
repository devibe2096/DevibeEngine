#pragma once
// The render layer boundary.
//
// Game / scene code talks ONLY to this interface. Everything that touches a specific graphics
// API (OpenGL today) lives in engine/src/render/<backend>/. To move to another API later
// (SDL3 GPU, Vulkan, D3D12, Metal ...), add a new backend that implements Renderer and the
// rest of the engine does not change.

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/render/material_ir.h"
#include "devibe/render/particles.h"
#include "devibe/render/post_process.h"

namespace devibe::platform {
class Window;
}

namespace devibe::render {

struct Vertex {
  glm::vec3 position;
  glm::vec2 uv;
  glm::vec3 normal{0.0f, 0.0f, 1.0f};
};

struct MeshHandle {
  std::uint32_t id = 0;
  bool valid() const { return id != 0; }
};

struct TextureHandle {
  std::uint32_t id = 0;
  bool valid() const { return id != 0; }
};

struct TextureDesc {
  int width = 0;
  int height = 0;
  const std::uint8_t* rgba = nullptr;  // width*height*4 bytes, rows top to bottom
  bool pixelated = true;               // sharp pixels when magnified
  bool repeat = false;                 // tile when UVs go beyond 0..1
};

enum class BlendMode : std::uint8_t {
  Cutout,  // opaque, pixels with alpha < 0.5 are dropped (paper cut-outs, ground)
  Alpha,   // see-through (soft shadows); drawn after all Cutout items
};

// Surfaces whose look is computed in the shader (no picture files): 16x16 "pixels" per block face.
enum class SurfaceMaterial : std::uint8_t {
  Texture,  // the item's texture
  Dirt,     // brown soil with darker specks and small stones
  Grass,    // green top; soil sides with a ragged green edge along the top
};

// Lights for lit drawing. The defaults are the built-in sun and sky (what a scene without
// placed lights gets).
struct LocalLight {
  glm::vec3 position{0.0f};
  glm::vec3 color{1.0f};    // already times intensity
  float range = 8.0f;
  bool spot = false;
  glm::vec3 direction{0.0f, -1.0f, 0.0f};
  float cosInner = 0.9f, cosOuter = 0.8f;
};
inline constexpr std::size_t kMaxLocalLights = 16;

struct SceneLights {
  glm::vec3 sunDirection = glm::normalize(glm::vec3{0.45f, 0.85f, 0.30f});  // toward the sun
  glm::vec3 sunColor{1.0f};
  glm::vec3 skyColor{1.0f};     // ambient light from above
  glm::vec3 groundColor{1.0f};  // ambient light from below
  std::vector<LocalLight> locals;  // at most kMaxLocalLights are used

  // Shadows of the sun (a shadow map, like Unreal's Directional Light with Cast Shadows). Off by
  // default: nothing extra is drawn. Solid lit things and things with a solid material cast them;
  // the ground, lit things, paper sprites and things with a material receive them.
  bool sunShadows = false;
  float shadowStrength = 0.85f;  // 0 no shadow .. 1 no sun light at all inside a shadow
  float shadowDistance = 30.0f;  // meters around shadowFocus that get shadows (smaller: sharper shadows)
  float shadowSoftness = 1.0f;   // how soft the edge is (0 hard .. 4 very soft)
  glm::vec3 shadowFocus{0.0f};   // the middle of the area with shadows (what the camera looks at)
};

struct DrawItem {
  MeshHandle mesh;
  TextureHandle texture;
  glm::mat4 model{1.0f};
  glm::vec4 tint{1.0f};
  glm::vec2 uvScale{1.0f};
  BlendMode blend = BlendMode::Cutout;
  // Lit: shaded by a sun light, and the texture is laid on in world space (1 texture repeat
  // per meter), so prototype blocks show a steady 1 m grid however they are scaled.
  bool lit = false;
  // Lit items only: a surface drawn by the shader itself instead of the texture.
  SurfaceMaterial material = SurfaceMaterial::Texture;
  // A material made in the material editor (createMaterial). When valid it decides how the item
  // looks and how it is blended; lit, material and blend above are not used. The tint is what
  // the material reads as "object color" (its alpha fades see-through materials); the texture is
  // what it reads as the item's own picture.
  MaterialHandle graph;
};

// A picture drawn off screen: material previews, thumbnails.
struct PreviewHandle {
  std::uint32_t id = 0;
  bool valid() const { return id != 0; }
};

struct PreviewScene {
  glm::mat4 viewProjection{1.0f};
  glm::vec3 eye{0.0f};
  SceneLights lights;
  glm::vec4 clearColor{0.08f, 0.08f, 0.08f, 1.0f};
  std::span<const DrawItem> items;
  bool unlit = false;  // materials show base color + emissive as they are, no lights (tests)
};

// ---- 2D overlay (screen space) ----
// Drawn after the whole 3D scene, on top of it, in window pixels: (0,0) = top left.
// This is what the UI layer (devibe/canvas) uses, like Godot's CanvasLayer.

struct Vertex2D {
  glm::vec2 position;  // pixels
  glm::vec2 uv;
  std::uint32_t color;  // RGBA8, R in the lowest byte
};

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
};

struct OverlayBatch {
  std::span<const Vertex2D> vertices;
  std::span<const std::uint32_t> indices;  // into vertices
  TextureHandle texture;                   // invalid = plain white (solid colors)
  Rect clip{0, 0, 1e9f, 1e9f};             // pixels outside are not drawn
  bool alphaOnlyTexture = false;           // texture is a font atlas: use its red channel as alpha
  MaterialHandle material;                 // valid: drawn by this material (no lights on the canvas) instead of the texture
  // With a material: window pixels -> canvas units. The material's "world position" is the
  // canvas position / 64 (64 canvas units count as one meter, like for 2D particles).
  glm::mat3 materialSpace{1.0f};
};

class Renderer {
 public:
  virtual ~Renderer() = default;

  virtual bool init(platform::Window& window) = 0;
  virtual const char* backendName() const = 0;

  virtual MeshHandle createMesh(std::span<const Vertex> vertices,
                                std::span<const std::uint32_t> indices) = 0;
  virtual TextureHandle createTexture(const TextureDesc& desc) = 0;
  // Replace part of a texture (rows top to bottom, w*h*4 bytes). Used for font glyphs.
  virtual void updateTexture(TextureHandle texture, int x, int y, int w, int h, const std::uint8_t* rgba) = 0;
  // The id the editor panels (Dear ImGui) draw this texture with, e.g. ImGui::Image. 0 if unknown.
  virtual std::uint64_t uiTextureId(TextureHandle texture) const = 0;

  // One frame: beginFrame -> setViewProjection -> submit... -> endFrame
  virtual void beginFrame(int framebufferWidth, int framebufferHeight, glm::vec4 clearColor) = 0;
  virtual void setViewProjection(const glm::mat4& viewProjection) = 0;
  virtual void submit(const DrawItem& item) = 0;
  // Light, color, bloom, blur and vignette for this frame (see post_process.h). `eye` is the
  // camera position, used to measure how far things are for the depth-of-field blur.
  virtual void setPostProcess(const PostProcessSettings& settings, glm::vec3 eye) = 0;
  // Lights for this frame (see SceneLights). The post process light settings multiply these.
  virtual void setLights(const SceneLights& lights) = 0;
  // 2D on top of the 3D scene, in submit order. Data is copied.
  virtual void submitOverlay(const OverlayBatch& batch) = 0;
  virtual void endFrame() = 0;

  // ---- GPU particles (devibe/render/particles.h)
  // A buffer of `capacity` particles on the graphics card. An invalid handle when there are none.
  virtual ParticleBufferHandle createParticleBuffer(std::uint32_t capacity) = 0;
  virtual void destroyParticleBuffer(ParticleBufferHandle buffer) = 0;
  virtual void resetParticles(ParticleBufferHandle buffer) = 0;  // every particle dead
  // One simulation step, done by the GPU right away.
  virtual void simulateParticles(ParticleBufferHandle buffer, const ParticleSimParams& params) = 0;
  // Draws the particles in this frame: with the 3D scene (after everything solid), or, for canvas
  // particles, on top in submit order like overlay batches.
  virtual void submitParticles(ParticleBufferHandle buffer, const ParticleDrawParams& params) = 0;
  // Reads the particles back from the graphics card (tests and counters; slow).
  virtual std::vector<ParticleState> readParticles(ParticleBufferHandle buffer) = 0;

  // ---- materials made of steps (devibe/render/material_ir.h)
  // Makes the shaders of a material. textures: one per MaterialProgram::textures entry (an invalid
  // one reads as white). Gives an invalid handle when the program is not well formed or the
  // shader does not compile; *error then says why.
  virtual MaterialHandle createMaterial(const MaterialProgram& program, std::span<const TextureHandle> textures,
                                        std::string* error = nullptr) = 0;
  // Replaces a material; everything drawn with the handle changes. False: it stays as it was.
  virtual bool updateMaterial(MaterialHandle material, const MaterialProgram& program, std::span<const TextureHandle> textures,
                              std::string* error = nullptr) = 0;
  virtual void destroyMaterial(MaterialHandle material) = 0;
  // Another value for one of the material's parameters, without making the shader again.
  virtual void setMaterialParam(MaterialHandle material, int index, glm::vec4 value) = 0;
  // The time materials see (seconds). Stays until set again.
  virtual void setTime(float seconds) = 0;

  // ---- pictures drawn off screen (not part of the frame; drawn right away)
  virtual PreviewHandle createPreview(int width, int height) = 0;
  virtual void destroyPreview(PreviewHandle preview) = 0;
  virtual void drawPreview(PreviewHandle preview, const PreviewScene& scene) = 0;
  // The id the editor panels draw the picture with (ImGui::Image). Its first row is the bottom
  // one (as OpenGL keeps pictures), so show it with the v coordinates swapped: uv0 (0,1), uv1 (1,0).
  virtual std::uint64_t previewTextureId(PreviewHandle preview) const = 0;
  virtual std::vector<std::uint8_t> readPreview(PreviewHandle preview) = 0;  // RGBA, rows top to bottom

  // Reads the current frame back (RGBA, rows top to bottom). Used for screenshots and tests.
  virtual std::vector<std::uint8_t> readPixels(int width, int height) = 0;

  virtual std::uint32_t drawCallsLastFrame() const = 0;
};

std::unique_ptr<Renderer> createOpenGLRenderer();

}  // namespace devibe::render
