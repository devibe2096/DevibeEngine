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
};

class Renderer {
 public:
  virtual ~Renderer() = default;

  virtual bool init(platform::Window& window) = 0;
  virtual const char* backendName() const = 0;

  virtual MeshHandle createMesh(std::span<const Vertex> vertices,
                                std::span<const std::uint32_t> indices) = 0;
  virtual TextureHandle createTexture(const TextureDesc& desc) = 0;

  // One frame: beginFrame -> setViewProjection -> submit... -> endFrame
  virtual void beginFrame(int framebufferWidth, int framebufferHeight, glm::vec4 clearColor) = 0;
  virtual void setViewProjection(const glm::mat4& viewProjection) = 0;
  virtual void submit(const DrawItem& item) = 0;
  virtual void endFrame() = 0;

  // Reads the current frame back (RGBA, rows top to bottom). Used for screenshots and tests.
  virtual std::vector<std::uint8_t> readPixels(int width, int height) = 0;

  virtual std::uint32_t drawCallsLastFrame() const = 0;
};

std::unique_ptr<Renderer> createOpenGLRenderer();

}  // namespace devibe::render
