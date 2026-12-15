// OpenGL 3.3 implementation of devibe::render::Renderer.

#include <algorithm>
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
out vec3 vLocal;
out vec3 vLocalNormal;
void main() {
  vLocal = aPosition;
  vLocalNormal = aNormal;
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
in vec3 vLocal;
in vec3 vLocalNormal;
uniform sampler2D uTexture;
uniform int uMaterial;  // 0 texture, 1 dirt, 2 grass (see render::SurfaceMaterial)
uniform vec4 uTint;
uniform float uAlphaCutoff;
uniform vec3 uFogColor;
uniform int uLit;
out vec4 oColor;

// ---- block surfaces made in the shader: a 16x16 grid of flat-colored "pixels" per face ----
float hash(vec3 p) { return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
vec3 dirt(vec3 t) {
  float h = hash(t);
  vec3 c = mix(vec3(0.40, 0.27, 0.17), vec3(0.54, 0.38, 0.24), h);
  if (hash(t + 3.3) < 0.08) c *= 0.72;                                        // dark specks
  if (hash(t + 7.1) > 0.94) c = vec3(0.47, 0.45, 0.42) * (0.85 + 0.3 * h);   // small stones
  return c;
}
vec3 grass(vec3 t) {
  float h = hash(t + 11.0);
  vec3 c = mix(vec3(0.29, 0.53, 0.19), vec3(0.42, 0.68, 0.25), h);
  if (hash(t + 5.0) > 0.88) c *= 0.80;
  return c;
}
vec3 blockSurface(int material) {
  vec3 p = vLocal + vec3(0.5, 0.0, 0.5);   // 0..1 inside the block
  vec3 an = abs(vLocalNormal);
  float face = vLocalNormal.y > 0.5 ? 0.0 : (vLocalNormal.y < -0.5 ? 1.0 : (an.x > an.z ? 2.0 + step(vLocalNormal.x, 0.0) : 4.0 + step(vLocalNormal.z, 0.0)));
  vec2 uv = face < 1.5 ? p.xz : (face < 3.5 ? p.zy : p.xy);
  vec2 texel = floor(clamp(uv, 0.0, 0.9999) * 16.0);
  vec3 t = vec3(texel, face);
  if (material == 2) {
    if (face < 0.5) return grass(t);
    if (face > 1.5) {
      float fromTop = 15.0 - texel.y;
      float edge = 2.0 + floor(hash(vec3(texel.x, 0.0, face)) * 3.0);   // ragged edge, 2..4 pixels
      if (fromTop < edge) return grass(t) * 0.92;
    }
  }
  return dirt(t);
}

void main() {
  vec4 c;
  if (uLit == 1) {
    vec3 n = normalize(vNormal);
    vec3 an = abs(n);
    vec2 uv = (an.y >= an.x && an.y >= an.z) ? vWorldPos.xz
            : (an.x >= an.z ? vWorldPos.zy : vWorldPos.xy);
    c = (uMaterial == 0 ? texture(uTexture, uv) : vec4(blockSurface(uMaterial), 1.0)) * uTint;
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

constexpr const char* kOverlayVertexSource = R"(#version 330 core
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
uniform vec2 uScreen;
out vec2 vUV;
out vec4 vColor;
void main() {
  vUV = aUV;
  vColor = aColor;
  vec2 p = aPosition / uScreen * 2.0 - 1.0;
  gl_Position = vec4(p.x, -p.y, 0.0, 1.0);
}
)";

constexpr const char* kOverlayFragmentSource = R"(#version 330 core
in vec2 vUV;
in vec4 vColor;
uniform sampler2D uTexture;
uniform int uAlphaOnly;
out vec4 fragColor;
void main() {
  vec4 t = texture(uTexture, vUV);
  fragColor = uAlphaOnly == 1 ? vec4(vColor.rgb, vColor.a * t.r) : vColor * t;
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
    if (overlayProgram_) DeleteProgram(overlayProgram_);
    if (overlayVbo_) DeleteBuffers(1, &overlayVbo_);
    if (overlayIbo_) DeleteBuffers(1, &overlayIbo_);
    if (overlayVao_) DeleteVertexArrays(1, &overlayVao_);
    if (whiteTexture_) DeleteTextures(1, &whiteTexture_);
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
    uMaterial_ = GetUniformLocation(program_, "uMaterial");
    UseProgram(program_);
    Uniform1i(GetUniformLocation(program_, "uTexture"), 0);

    overlayProgram_ = linkProgram(kOverlayVertexSource, kOverlayFragmentSource);
    if (!overlayProgram_) return false;
    uScreen_ = GetUniformLocation(overlayProgram_, "uScreen");
    uAlphaOnly_ = GetUniformLocation(overlayProgram_, "uAlphaOnly");
    UseProgram(overlayProgram_);
    Uniform1i(GetUniformLocation(overlayProgram_, "uTexture"), 0);
    GenVertexArrays(1, &overlayVao_);
    GenBuffers(1, &overlayVbo_);
    GenBuffers(1, &overlayIbo_);
    BindVertexArray(overlayVao_);
    BindBuffer(kArrayBuffer, overlayVbo_);
    BindBuffer(kElementArrayBuffer, overlayIbo_);
    EnableVertexAttribArray(0);
    VertexAttribPointer(0, 2, kFloat, kFalse, sizeof(Vertex2D), reinterpret_cast<const void*>(offsetof(Vertex2D, position)));
    EnableVertexAttribArray(1);
    VertexAttribPointer(1, 2, kFloat, kFalse, sizeof(Vertex2D), reinterpret_cast<const void*>(offsetof(Vertex2D, uv)));
    EnableVertexAttribArray(2);
    VertexAttribPointer(2, 4, kUnsignedByte, kTrue, sizeof(Vertex2D), reinterpret_cast<const void*>(offsetof(Vertex2D, color)));
    BindVertexArray(0);
    const std::uint8_t white[4] = {255, 255, 255, 255};
    GenTextures(1, &whiteTexture_);
    BindTexture(kTexture2D, whiteTexture_);
    TexImage2D(kTexture2D, 0, static_cast<GLint>(kRGBA8), 1, 1, 0, kRGBA, kUnsignedByte, white);
    TexParameteri(kTexture2D, kTextureMagFilter, static_cast<GLint>(kNearest));
    TexParameteri(kTexture2D, kTextureMinFilter, static_cast<GLint>(kNearest));
    return true;
  }

  GLuint linkProgram(const char* vsSource, const char* fsSource) {
    const GLuint vs = compileShader(kVertexShader, vsSource);
    const GLuint fs = compileShader(kFragmentShader, fsSource);
    if (!vs || !fs) return 0;
    const GLuint program = CreateProgram();
    AttachShader(program, vs);
    AttachShader(program, fs);
    LinkProgram(program);
    DeleteShader(vs);
    DeleteShader(fs);
    GLint ok = 0;
    GetProgramiv(program, kLinkStatus, &ok);
    if (!ok) {
      char log[2048] = {};
      GetProgramInfoLog(program, sizeof(log), nullptr, log);
      std::fprintf(stderr, "[Render] shader link error:\n%s\n", log);
      DeleteProgram(program);
      return 0;
    }
    return program;
  }

  void updateTexture(TextureHandle texture, int x, int y, int w, int h, const std::uint8_t* rgba) override {
    if (!texture.valid() || texture.id > textures_.size() || w <= 0 || h <= 0) return;
    BindTexture(kTexture2D, textures_[texture.id - 1]);
    PixelStorei(kUnpackAlignment, 1);
    TexSubImage2D(kTexture2D, 0, x, y, w, h, kRGBA, kUnsignedByte, rgba);
    if (mipmapped_.size() >= texture.id && mipmapped_[texture.id - 1]) GenerateMipmap(kTexture2D);
  }

  void submitOverlay(const OverlayBatch& batch) override {
    if (batch.vertices.empty() || batch.indices.empty()) return;
    OverlayCommand c;
    c.firstIndex = overlayIndices_.size();
    c.indexCount = batch.indices.size();
    c.texture = batch.texture;
    c.clip = batch.clip;
    c.alphaOnly = batch.alphaOnlyTexture;
    const auto base = static_cast<std::uint32_t>(overlayVertices_.size());
    overlayVertices_.insert(overlayVertices_.end(), batch.vertices.begin(), batch.vertices.end());
    for (std::uint32_t i : batch.indices) overlayIndices_.push_back(base + i);
    overlayCommands_.push_back(c);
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
    mipmapped_.push_back(true);
    return TextureHandle{static_cast<std::uint32_t>(textures_.size())};
  }

  void beginFrame(int width, int height, glm::vec4 clear) override {
    items_.clear();
    overlayVertices_.clear();
    overlayIndices_.clear();
    overlayCommands_.clear();
    frameWidth_ = width;
    frameHeight_ = height;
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
    drawOverlay();
    Disable(kBlend);
    BindVertexArray(0);
  }

  void drawOverlay() {
    if (overlayCommands_.empty()) return;
    Disable(kDepthTest);
    Enable(kBlend);
    BlendFunc(kSrcAlpha, kOneMinusSrcAlpha);
    UseProgram(overlayProgram_);
    Uniform2fv(uScreen_, 1, glm::value_ptr(glm::vec2(frameWidth_, frameHeight_)));
    BindVertexArray(overlayVao_);
    BindBuffer(kArrayBuffer, overlayVbo_);
    BufferData(kArrayBuffer, static_cast<GLsizeiptr>(overlayVertices_.size() * sizeof(Vertex2D)),
               overlayVertices_.data(), kStreamDraw);
    BindBuffer(kElementArrayBuffer, overlayIbo_);
    BufferData(kElementArrayBuffer, static_cast<GLsizeiptr>(overlayIndices_.size() * 4), overlayIndices_.data(),
               kStreamDraw);
    Enable(kScissorTest);
    for (const OverlayCommand& c : overlayCommands_) {
      const GLuint tex = (c.texture.valid() && c.texture.id <= textures_.size()) ? textures_[c.texture.id - 1]
                                                                                   : whiteTexture_;
      BindTexture(kTexture2D, tex);
      Uniform1i(uAlphaOnly_, c.alphaOnly ? 1 : 0);
      const float x0 = std::max(0.0f, c.clip.x), y0 = std::max(0.0f, c.clip.y);
      const float x1 = std::min(static_cast<float>(frameWidth_), c.clip.x + c.clip.w);
      const float y1 = std::min(static_cast<float>(frameHeight_), c.clip.y + c.clip.h);
      if (x1 <= x0 || y1 <= y0) continue;
      Scissor(static_cast<GLint>(x0), static_cast<GLint>(frameHeight_ - y1), static_cast<GLsizei>(x1 - x0),
              static_cast<GLsizei>(y1 - y0));
      DrawElements(kTriangles, static_cast<GLsizei>(c.indexCount), kUnsignedInt,
                   reinterpret_cast<const void*>(c.firstIndex * 4));
      ++drawCalls_;
    }
    Disable(kScissorTest);
    Enable(kDepthTest);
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
    Uniform1i(uMaterial_, item.lit ? static_cast<int>(item.material) : 0);
    BindVertexArray(m.vao);
    DrawElements(kTriangles, m.indexCount, kUnsignedInt, nullptr);
    ++drawCalls_;
  }

  bool loaded_ = false;
  GLuint program_ = 0;
  GLint uViewProjection_ = -1, uModel_ = -1, uUVScale_ = -1, uTint_ = -1, uAlphaCutoff_ = -1,
        uFogColor_ = -1, uLit_ = -1, uMaterial_ = -1;
  std::vector<GLMesh> meshes_;
  std::vector<GLuint> textures_;
  std::vector<DrawItem> items_;
  std::vector<bool> mipmapped_;
  struct OverlayCommand {
    std::size_t firstIndex = 0, indexCount = 0;
    TextureHandle texture;
    Rect clip;
    bool alphaOnly = false;
  };
  GLuint overlayProgram_ = 0, overlayVao_ = 0, overlayVbo_ = 0, overlayIbo_ = 0, whiteTexture_ = 0;
  GLint uScreen_ = -1, uAlphaOnly_ = -1;
  std::vector<Vertex2D> overlayVertices_;
  std::vector<std::uint32_t> overlayIndices_;
  std::vector<OverlayCommand> overlayCommands_;
  int frameWidth_ = 1, frameHeight_ = 1;
  glm::mat4 viewProjection_{1.0f};
  glm::vec4 clearColor_{0.0f};
  std::uint32_t drawCalls_ = 0;
};

}  // namespace

std::unique_ptr<Renderer> createOpenGLRenderer() { return std::make_unique<OpenGLRenderer>(); }

}  // namespace devibe::render
