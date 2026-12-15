#pragma once
// GPU particles on OpenGL 3.3: the particles live in a vertex buffer, a vertex shader moves them
// (transform feedback writes the result into a second buffer, the two swap every step), and they
// are drawn as instanced quads. Only files in engine/src/render/gl/ include this.

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/render/particles.h"
#include "gl_functions.h"

namespace devibe::render {

class GLParticles {
 public:
  bool init();  // false: the shaders did not build (then there are no GPU particles)
  void shutdown();
  bool ready() const { return simProgram_ != 0 && drawProgram_ != 0; }

  ParticleBufferHandle create(std::uint32_t capacity);
  void destroy(ParticleBufferHandle handle);
  void reset(ParticleBufferHandle handle);  // every particle dead
  std::uint32_t capacity(ParticleBufferHandle handle) const;

  // The scene the camera saw last frame, for particles that bounce off it (depthTexture 0 = none).
  struct SceneView {
    gl::GLuint depthTexture = 0;
    glm::mat4 viewProjection{1.0f}, invViewProjection{1.0f};
    glm::vec3 cameraPosition{0.0f};
  };
  void simulate(ParticleBufferHandle handle, const ParticleSimParams& params, const SceneView& scene);

  struct DrawView {
    glm::mat4 viewProjection{1.0f};
    glm::vec3 cameraRight{1, 0, 0}, cameraUp{0, 1, 0}, cameraPosition{0.0f};
    glm::vec2 framebufferSize{1.0f};
    gl::GLuint texture = 0;  // for ParticleSprite::Texture
  };
  // Sets blending itself; the caller sets the depth test.
  void draw(ParticleBufferHandle handle, const ParticleDrawParams& params, const DrawView& view);

  std::vector<ParticleState> read(ParticleBufferHandle handle);

 private:
  struct Buffer {
    gl::GLuint vbo[2] = {0, 0};
    gl::GLuint simVao[2] = {0, 0};
    gl::GLuint drawVao[2] = {0, 0};
    std::uint32_t capacity = 0;
    int current = 0;  // which of the two buffers holds the newest state
    bool used = false;
  };
  Buffer* find(ParticleBufferHandle handle);
  const Buffer* find(ParticleBufferHandle handle) const;
  void release(Buffer& b);
  gl::GLint sim(const char* name) const;
  gl::GLint drw(const char* name) const;

  std::vector<Buffer> buffers_;
  gl::GLuint simProgram_ = 0, drawProgram_ = 0;
};

}  // namespace devibe::render
