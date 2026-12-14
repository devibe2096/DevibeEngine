// OpenGL 3.3 implementation of devibe::render::Renderer.

#include <cstdio>
#include <cstring>
#include <vector>

#include <glm/gtc/type_ptr.hpp>

#include "devibe/platform/window.h"
#include "devibe/render/renderer.h"
#include "gl_functions.h"

namespace devibe::render {
namespace {

using namespace devibe::gl;

constexpr const char* kVertexSource = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec3 aNormal;
uniform mat4 uViewProjection;
uniform mat4 uModel;
uniform vec2 uUVScale;
out vec2 vUV;
out float vDepth;
out vec3 vWorldPos;
out vec3 vNormal;
void main() {
  vec4 world = uModel * vec4(aPosition, 1.0);
  gl_Position = uViewProjection * world;
  vUV = aUV * uUVScale;
  vDepth = gl_Position.w;
  vWorldPos = world.xyz;
  vNormal = mat3(transpose(inverse(uModel))) * aNormal;
}
)";

constexpr const char* kFragmentSource = R"(#version 330 core
in vec2 vUV;
in float vDepth;
in vec3 vWorldPos;
in vec3 vNormal;
uniform sampler2D uTexture;
uniform vec4 uTint;
uniform float uAlphaCutoff;
uniform vec3 uFogColor;
uniform int uLit;
out vec4 oColor;
void main() {
  vec4 c;
  if (uLit == 1) {
    vec3 n = normalize(vNormal);
    vec3 an = abs(n);
    vec2 uv = (an.y >= an.x && an.y >= an.z) ? vWorldPos.xz
            : (an.x >= an.z ? vWorldPos.zy : vWorldPos.xy);
    c = texture(uTexture, uv) * uTint;
    float sun = max(dot(n, normalize(vec3(0.45, 0.85, 0.30))), 0.0);
    c.rgb *= 0.50 + 0.42 * sun + 0.10 * n.y;
  } else {
    c = texture(uTexture, vUV) * uTint;
  }
  if (c.a < uAlphaCutoff) discard;
  // gentle distance haze so the far ground fades into the sky
  float fog = clamp((vDepth - 22.0) / 40.0, 0.0, 0.6);
  oColor = vec4(mix(c.rgb, uFogColor, fog), uAlphaCutoff > 0.0 ? 1.0 : c.a);
}
)";

GLuint compileShader(GLenum type, const char* source) {
  const GLuint shader = CreateShader(type);
  ShaderSource(shader, 1, &source, nullptr);
  CompileShader(shader);
  GLint ok = 0;
  GetShaderiv(shader, kCompileStatus, &ok);
  if (!ok) {
    char log[2048] = {};
    GetShaderInfoLog(shader, sizeof(log), nullptr, log);
    std::fprintf(stderr, "[Render] shader compile error:\n%s\n", log);
    DeleteShader(shader);
    return 0;
  }
  return shader;
}

struct GLMesh {
  GLuint vao = 0, vbo = 0, ibo = 0;
  GLsizei indexCount = 0;
};

class OpenGLRenderer final : public Renderer {
 public:
  ~OpenGLRenderer() override {
    if (!loaded_) return;
    for (GLMesh& m : meshes_) {
      DeleteBuffers(1, &m.vbo);
      DeleteBuffers(1, &m.ibo);
      DeleteVertexArrays(1, &m.vao);
    }
    if (!textures_.empty()) DeleteTextures(static_cast<GLsizei>(textures_.size()), textures_.data());
    if (program_) DeleteProgram(program_);
  }

  bool init(platform::Window& window) override {
    const char* missing = nullptr;
    if (!loadFunctions(window.graphicsProcLoader(), &missing)) {
      std::fprintf(stderr, "[Render] OpenGL function not available: %s\n", missing);
      return false;
    }
    loaded_ = true;
    std::printf("[Render] OpenGL %s / %s\n", reinterpret_cast<const char*>(GetString(kVersion)),
                reinterpret_cast<const char*>(GetString(kRendererString)));

    const GLuint vs = compileShader(kVertexShader, kVertexSource);
    const GLuint fs = compileShader(kFragmentShader, kFragmentSource);
    if (!vs || !fs) return false;
    program_ = CreateProgram();
    AttachShader(program_, vs);
    AttachShader(program_, fs);
    LinkProgram(program_);
    DeleteShader(vs);
    DeleteShader(fs);
    GLint ok = 0;
    GetProgramiv(program_, kLinkStatus, &ok);
    if (!ok) {
      char log[2048] = {};
      GetProgramInfoLog(program_, sizeof(log), nullptr, log);
      std::fprintf(stderr, "[Render] shader link error:\n%s\n", log);
      return false;
    }
    uViewProjection_ = GetUniformLocation(program_, "uViewProjection");
    uModel_ = GetUniformLocation(program_, "uModel");
    uUVScale_ = GetUniformLocation(program_, "uUVScale");
    uTint_ = GetUniformLocation(program_, "uTint");
    uAlphaCutoff_ = GetUniformLocation(program_, "uAlphaCutoff");
    uFogColor_ = GetUniformLocation(program_, "uFogColor");
    uLit_ = GetUniformLocation(program_, "uLit");
    UseProgram(program_);
    Uniform1i(GetUniformLocation(program_, "uTexture"), 0);
    return true;
  }

  const char* backendName() const override { return "OpenGL 3.3"; }

  MeshHandle createMesh(std::span<const Vertex> vertices,
                        std::span<const std::uint32_t> indices) override {
    GLMesh m;
    GenVertexArrays(1, &m.vao);
    GenBuffers(1, &m.vbo);
    GenBuffers(1, &m.ibo);
    BindVertexArray(m.vao);
    BindBuffer(kArrayBuffer, m.vbo);
    BufferData(kArrayBuffer, static_cast<GLsizeiptr>(vertices.size_bytes()), vertices.data(), kStaticDraw);
    BindBuffer(kElementArrayBuffer, m.ibo);
    BufferData(kElementArrayBuffer, static_cast<GLsizeiptr>(indices.size_bytes()), indices.data(), kStaticDraw);
    EnableVertexAttribArray(0);
    VertexAttribPointer(0, 3, kFloat, kFalse, sizeof(Vertex),
                        reinterpret_cast<const void*>(offsetof(Vertex, position)));
    EnableVertexAttribArray(1);
    VertexAttribPointer(1, 2, kFloat, kFalse, sizeof(Vertex),
                        reinterpret_cast<const void*>(offsetof(Vertex, uv)));
    EnableVertexAttribArray(2);
    VertexAttribPointer(2, 3, kFloat, kFalse, sizeof(Vertex),
                        reinterpret_cast<const void*>(offsetof(Vertex, normal)));
    BindVertexArray(0);
    m.indexCount = static_cast<GLsizei>(indices.size());
    meshes_.push_back(m);
    return MeshHandle{static_cast<std::uint32_t>(meshes_.size())};
  }

  TextureHandle createTexture(const TextureDesc& desc) override {
    GLuint tex = 0;
    GenTextures(1, &tex);
    BindTexture(kTexture2D, tex);
    PixelStorei(kUnpackAlignment, 1);
    TexImage2D(kTexture2D, 0, static_cast<GLint>(kRGBA8), desc.width, desc.height, 0, kRGBA,
               kUnsignedByte, desc.rgba);
    GenerateMipmap(kTexture2D);
    const GLint wrap = static_cast<GLint>(desc.repeat ? kRepeat : kClampToEdge);
    TexParameteri(kTexture2D, kTextureWrapS, wrap);
    TexParameteri(kTexture2D, kTextureWrapT, wrap);
    TexParameteri(kTexture2D, kTextureMagFilter, static_cast<GLint>(desc.pixelated ? kNearest : kLinear));
    TexParameteri(kTexture2D, kTextureMinFilter,
                  static_cast<GLint>(desc.pixelated ? kNearestMipmapLinear : kLinearMipmapLinear));
    textures_.push_back(tex);
    return TextureHandle{static_cast<std::uint32_t>(textures_.size())};
  }

  void beginFrame(int width, int height, glm::vec4 clear) override {
    items_.clear();
    drawCalls_ = 0;
    clearColor_ = clear;
    Viewport(0, 0, width, height);
    ClearColor(clear.r, clear.g, clear.b, clear.a);
    DepthMask(kTrue);
    Clear(kColorBufferBit | kDepthBufferBit);
  }

  void setViewProjection(const glm::mat4& vp) override { viewProjection_ = vp; }

  void submit(const DrawItem& item) override { items_.push_back(item); }

  void endFrame() override {
    UseProgram(program_);
    UniformMatrix4fv(uViewProjection_, 1, kFalse, glm::value_ptr(viewProjection_));
    Uniform3f(uFogColor_, clearColor_.r, clearColor_.g, clearColor_.b);
    ActiveTexture(kTexture0);
    Enable(kDepthTest);
    DepthFunc(kLequal);
    Disable(kCullFace);  // paper quads are seen from both sides (mirroring flips them)
    Enable(kMultisample);

    // Pass 1: opaque / cut-out
    Disable(kBlend);
    DepthMask(kTrue);
    Uniform1f(uAlphaCutoff_, 0.5f);
    for (const DrawItem& item : items_)
      if (item.blend == BlendMode::Cutout) draw(item);

    // Pass 2: see-through, does not write depth
    Enable(kBlend);
    BlendFunc(kSrcAlpha, kOneMinusSrcAlpha);
    DepthMask(kFalse);
    Uniform1f(uAlphaCutoff_, 0.0f);
    for (const DrawItem& item : items_)
      if (item.blend == BlendMode::Alpha) draw(item);

    DepthMask(kTrue);
    Disable(kBlend);
    BindVertexArray(0);
  }

  std::vector<std::uint8_t> readPixels(int width, int height) override {
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4);
    PixelStorei(kPackAlignment, 1);
    ReadPixels(0, 0, width, height, kRGBA, kUnsignedByte, pixels.data());
    // OpenGL gives rows bottom-to-top; flip to top-to-bottom.
    const std::size_t row = static_cast<std::size_t>(width) * 4;
    std::vector<std::uint8_t> tmp(row);
    for (int y = 0; y < height / 2; ++y) {
      std::uint8_t* a = pixels.data() + row * y;
      std::uint8_t* b = pixels.data() + row * (height - 1 - y);
      std::memcpy(tmp.data(), a, row);
      std::memcpy(a, b, row);
      std::memcpy(b, tmp.data(), row);
    }
    return pixels;
  }

  std::uint32_t drawCallsLastFrame() const override { return drawCalls_; }

 private:
  void draw(const DrawItem& item) {
    if (!item.mesh.valid() || item.mesh.id > meshes_.size()) return;
    const GLMesh& m = meshes_[item.mesh.id - 1];
    const GLuint tex = (item.texture.valid() && item.texture.id <= textures_.size())
                           ? textures_[item.texture.id - 1]
                           : 0;
    BindTexture(kTexture2D, tex);
    UniformMatrix4fv(uModel_, 1, kFalse, glm::value_ptr(item.model));
    Uniform2fv(uUVScale_, 1, glm::value_ptr(item.uvScale));
    Uniform4fv(uTint_, 1, glm::value_ptr(item.tint));
    Uniform1i(uLit_, item.lit ? 1 : 0);
    BindVertexArray(m.vao);
    DrawElements(kTriangles, m.indexCount, kUnsignedInt, nullptr);
    ++drawCalls_;
  }

  bool loaded_ = false;
  GLuint program_ = 0;
  GLint uViewProjection_ = -1, uModel_ = -1, uUVScale_ = -1, uTint_ = -1, uAlphaCutoff_ = -1,
        uFogColor_ = -1, uLit_ = -1;
  std::vector<GLMesh> meshes_;
  std::vector<GLuint> textures_;
  std::vector<DrawItem> items_;
  glm::mat4 viewProjection_{1.0f};
  glm::vec4 clearColor_{0.0f};
  std::uint32_t drawCalls_ = 0;
};

}  // namespace

std::unique_ptr<Renderer> createOpenGLRenderer() { return std::make_unique<OpenGLRenderer>(); }

}  // namespace devibe::render
