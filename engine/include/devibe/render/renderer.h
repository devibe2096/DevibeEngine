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
#include <vector>

#include <glm/glm.hpp>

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

  // Reads the current frame back (RGBA, rows top to bottom). Used for screenshots and tests.
  virtual std::vector<std::uint8_t> readPixels(int width, int height) = 0;

  virtual std::uint32_t drawCallsLastFrame() const = 0;
};

std::unique_ptr<Renderer> createOpenGLRenderer();

}  // namespace devibe::render
