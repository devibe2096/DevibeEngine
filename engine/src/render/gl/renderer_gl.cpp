// OpenGL 3.3 implementation of devibe::render::Renderer.

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "devibe/platform/window.h"
#include "devibe/render/renderer.h"
#include "gl_functions.h"
#include "material_gl.h"
#include "particles_gl.h"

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
out vec4 oColor;
)";

// (between the two parts comes kSunShadowGlsl: the sun's shadow map)
constexpr const char* kFragmentBody = R"(
// Point and spot lights at this spot. n = surface normal, or zero for paper sprites (lit from any side).
vec3 localLights(vec3 p, vec3 n) {
  vec3 sum = vec3(0.0);
  for (int i = 0; i < uLightCount; ++i) {
    vec3 toLight = uLightPos[i] - p;
    float d = length(toLight);
    vec4 prm = uLightParams[i];
    if (d >= prm.x) continue;
    vec3 l = toLight / max(d, 1e-4);
    float f = 1.0 - (d * d) / (prm.x * prm.x);
    float atten = f * f;
    float facing = dot(n, n) > 0.0 ? max(dot(n, l), 0.0) : 0.6;
    if (prm.w > 0.5) atten *= smoothstep(prm.z, prm.y, dot(-l, uLightDir[i]));
    sum += uLightColor[i] * atten * facing;
  }
  return sum;
}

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
    float sun = max(dot(n, uSunDir), 0.0);
    if (sun > 0.0) sun *= sunShadow(vWorldPos, n);
    vec3 ambient = mix(uGround, uSky, 0.5 + 0.5 * n.y) * (0.50 + 0.10 * n.y);
    c.rgb *= ambient + 0.42 * sun * uSun + localLights(vWorldPos, n);
  } else {
    c = texture(uTexture, vUV) * uTint;
    // paper sprites and the ground take the scene's light color too (lit evenly, from any side),
    // and stand in the shadows of solid things
    c.rgb *= 0.58 * mix(uGround, uSky, 0.75) + 0.42 * uSun * sunShadow(vWorldPos, vec3(0.0, 1.0, 0.0)) + localLights(vWorldPos, vec3(0.0));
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

// errorOut: where the compiler's message goes (a material made by the user); without it, to the log.
GLuint compileShader(GLenum type, const char* source, std::string* errorOut = nullptr) {
  const GLuint shader = CreateShader(type);
  ShaderSource(shader, 1, &source, nullptr);
  CompileShader(shader);
  GLint ok = 0;
  GetShaderiv(shader, kCompileStatus, &ok);
  if (!ok) {
    char log[2048] = {};
    GetShaderInfoLog(shader, sizeof(log), nullptr, log);
    if (errorOut) *errorOut = log;
    else std::fprintf(stderr, "[Render] shader compile error:\n%s\n", log);
    DeleteShader(shader);
    return 0;
  }
  return shader;
}

// The uniforms every shader that draws scene items has (the built-in one and each material's).
struct SceneUniforms {
  GLint viewProjection = -1, model = -1, uvScale = -1, tint = -1, fogColor = -1, sun = -1, sunDir = -1, sky = -1, ground = -1,
        lightCount = -1, lightPos = -1, lightColor = -1, lightDir = -1, lightParams = -1, shadowMap = -1, shadowMatrix = -1,
        shadowParams = -1;
  void find(GLuint program) {
    shadowMap = GetUniformLocation(program, "uShadowMap");
    shadowMatrix = GetUniformLocation(program, "uShadowMatrix");
    shadowParams = GetUniformLocation(program, "uShadowParams");
    viewProjection = GetUniformLocation(program, "uViewProjection");
    model = GetUniformLocation(program, "uModel");
    uvScale = GetUniformLocation(program, "uUVScale");
    tint = GetUniformLocation(program, "uTint");
    fogColor = GetUniformLocation(program, "uFogColor");
    sun = GetUniformLocation(program, "uSun");
    sunDir = GetUniformLocation(program, "uSunDir");
    sky = GetUniformLocation(program, "uSky");
    ground = GetUniformLocation(program, "uGround");
    lightCount = GetUniformLocation(program, "uLightCount");
    lightPos = GetUniformLocation(program, "uLightPos");
    lightColor = GetUniformLocation(program, "uLightColor");
    lightDir = GetUniformLocation(program, "uLightDir");
    lightParams = GetUniformLocation(program, "uLightParams");
  }
};

// A material from the material editor, as shaders (see material_gl.h).
struct GLMaterial {
  bool used = false;
  MaterialProgram source;
  GLuint program = 0;        // for things in the 3D scene
  SceneUniforms u;
  GLint uEye = -1, uTime = -1, uOpacityClip = -1, uParams = -1, uShowUnlit = -1;
  GLuint canvasProgram = 0;  // for 2D things; made the first time one is drawn
  bool canvasTried = false;
  GLint cScreen = -1, cToCanvas = -1, cTime = -1, cOpacityClip = -1, cParams = -1;
  std::vector<glm::vec4> params;  // the parameters' values now
  std::vector<GLuint> textures;   // one per texture slot
  std::uint64_t uniformsFor = 0;  // the drawing pass the per-frame uniforms were last set for
};

// ---- post process: full-screen passes ----
constexpr const char* kFullscreenVertexSource = R"(#version 330 core
out vec2 vUV;
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  vUV = p;
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Half or quarter size copy. With uThreshold >= 0 only the bright part is kept (for bloom).
constexpr const char* kDownsampleSource = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uSource;
uniform vec2 uTexel;
uniform float uThreshold;
out vec4 oColor;
void main() {
  vec3 c = 0.25 * (texture(uSource, vUV + uTexel * vec2(-0.5, -0.5)).rgb + texture(uSource, vUV + uTexel * vec2(0.5, -0.5)).rgb +
                   texture(uSource, vUV + uTexel * vec2(-0.5, 0.5)).rgb + texture(uSource, vUV + uTexel * vec2(0.5, 0.5)).rgb);
  if (uThreshold >= 0.0) {
    float b = max(c.r, max(c.g, c.b));
    float soft = clamp(b - uThreshold + 0.1, 0.0, 0.2);
    soft = soft * soft / 0.8;
    c *= max(soft, b - uThreshold) / max(b, 1e-4);
  }
  oColor = vec4(c, 1.0);
}
)";

// One direction of a 9-tap gaussian blur.
constexpr const char* kBlurSource = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uSource;
uniform vec2 uStep;
out vec4 oColor;
void main() {
  const float w[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
  vec3 c = texture(uSource, vUV).rgb * w[0];
  for (int i = 1; i < 5; ++i) {
    c += texture(uSource, vUV + uStep * float(i)).rgb * w[i];
    c += texture(uSource, vUV - uStep * float(i)).rgb * w[i];
  }
  oColor = vec4(c, 1.0);
}
)";

constexpr const char* kCompositeSource = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uScene;
uniform sampler2D uBlurred;
uniform sampler2D uBloom;
uniform sampler2D uDepth;
uniform mat4 uInvViewProjection;
uniform vec3 uEye;
uniform float uFocusDistance, uFocusRange, uDofAmount, uTiltShift;
uniform float uBloomIntensity;
uniform float uExposure, uContrast, uSaturation, uTemperature, uVignette;
uniform vec3 uFilter;
uniform sampler2D uAO;       // how open each spot is (1 open .. 0 closed in), half size
uniform float uAOIntensity;
uniform int uTonemapper;     // 0 none, 1 ACES filmic
uniform float uChromatic, uGrain, uTime;
out vec4 oColor;
void main() {
  vec3 c = texture(uScene, vUV).rgb;
  if (uChromatic > 0.0) {
    // a lens bends each color a little differently: red and blue come apart toward the edges
    vec2 fromMiddle = vUV - 0.5;
    vec2 shift = fromMiddle * dot(fromMiddle, fromMiddle) * 0.05 * uChromatic;
    c.r = texture(uScene, vUV - shift).r;
    c.b = texture(uScene, vUV + shift).b;
  }

  // depth of field: how far is this pixel from the camera, and how far from the focus
  float d = texture(uDepth, vUV).r;
  vec4 w = uInvViewProjection * vec4(vec3(vUV, d) * 2.0 - 1.0, 1.0);
  float dist = d >= 1.0 ? 1e4 : length(w.xyz / w.w - uEye);
  float coc = clamp((abs(dist - uFocusDistance) - 0.5 * uFocusRange) / max(0.6 * uFocusDistance, 1.0), 0.0, 1.0);
  float tilt = clamp((abs(vUV.y - 0.5) * 2.0 - 0.3) / 0.7, 0.0, 1.0) * uTiltShift;
  float blur = clamp(max(coc * uDofAmount, tilt), 0.0, 1.0);
  c = mix(c, texture(uBlurred, vUV).rgb, blur);

  // ambient occlusion: corners and gaps are darker (less so where the picture is out of focus)
  if (uAOIntensity > 0.0) c *= max(1.0 - uAOIntensity * (1.0 - texture(uAO, vUV).r) * (1.0 - 0.6 * blur), 0.0);

  c += texture(uBloom, vUV).rgb * uBloomIntensity;

  // color
  c *= exp2(uExposure);
  c *= vec3(1.0 + 0.12 * uTemperature, 1.0 + 0.02 * uTemperature, 1.0 - 0.14 * uTemperature);
  c *= uFilter;
  if (uTonemapper == 1) {
    // ACES filmic curve (Narkowicz' fit), on linear light: very bright parts roll off softly
    // toward white instead of being cut off
    vec3 x = pow(max(c, vec3(0.0)), vec3(2.2)) * 0.6;
    x = clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
    c = pow(x, vec3(1.0 / 2.2));
  }
  c = (c - 0.5) * uContrast + 0.5;
  float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
  c = mix(vec3(luma), c, uSaturation);
  float v = length(vUV - 0.5) * 1.4142;
  c *= 1.0 - uVignette * smoothstep(0.35, 1.0, v);
  if (uGrain > 0.0) {
    // film grain: fine noise that changes 24 times a second
    vec2 g = gl_FragCoord.xy + mod(floor(uTime * 24.0), 64.0) * vec2(37.0, 17.0);
    c += (fract(sin(dot(g, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) * 0.12 * uGrain;
  }
  oColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

// Ambient occlusion from the depth picture alone (half size): for each pixel, eight spots around
// it on the open side of its surface; the more of them are behind something, the darker.
constexpr const char* kAmbientOcclusionSource = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uDepth;
uniform mat4 uInvViewProjection;
uniform mat4 uViewProjection;
uniform vec3 uEye;
uniform float uRadius;
out vec4 oColor;
vec3 worldAt(vec2 uv) {
  float d = textureLod(uDepth, uv, 0.0).r;
  vec4 w = uInvViewProjection * vec4(vec3(uv, d) * 2.0 - 1.0, 1.0);
  return w.xyz / w.w;
}
float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
void main() {
  vec3 p = worldAt(vUV);
  vec3 n = normalize(cross(dFdx(p), dFdy(p)));  // the surface's normal, from how the position changes across the screen
  if (textureLod(uDepth, vUV, 0.0).r >= 1.0) {
    oColor = vec4(1.0);  // the sky
    return;
  }
  if (dot(n, uEye - p) < 0.0) n = -n;
  float dp = distance(p, uEye);
  // the directions are turned differently in each pixel of a 4x4 block (the blur afterwards evens it out)
  vec2 cell = mod(floor(gl_FragCoord.xy), 4.0);
  vec3 turn = normalize(vec3(hash(cell), hash(cell + 7.3), hash(cell + 13.1)) * 2.0 - 1.0 + 1e-4);
  const vec3 kDirs[8] = vec3[](
      vec3(0.53, 0.12, 0.31), vec3(-0.28, 0.44, 0.19), vec3(0.11, -0.52, 0.47), vec3(-0.61, -0.21, 0.33),
      vec3(0.24, 0.69, -0.37), vec3(-0.15, -0.34, -0.71), vec3(0.78, -0.31, -0.22), vec3(-0.42, 0.57, -0.63));
  float closed = 0.0;
  for (int i = 0; i < 8; ++i) {
    vec3 dir = reflect(kDirs[i], turn);
    if (dot(dir, n) < 0.0) dir = -dir;
    vec3 s = p + n * 0.03 + dir * uRadius;
    vec4 clip = uViewProjection * vec4(s, 1.0);
    if (clip.w <= 0.0) continue;
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) continue;
    if (textureLod(uDepth, uv, 0.0).r >= 1.0) continue;
    float dq = distance(worldAt(uv), uEye);  // what the camera sees in that direction
    float ds = distance(s, uEye);
    float nearby = smoothstep(0.0, 1.0, uRadius / max(abs(dp - dq), 1e-4));  // far-away things do not count
    closed += (dq < ds - 0.03 ? 1.0 : 0.0) * nearby;
  }
  oColor = vec4(vec3(1.0 - closed / 8.0), 1.0);
}
)";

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
    particles_.shutdown();
    for (GLMaterial& m : materials_) releaseMaterial(m);
    for (Preview& p : previews_) releasePreview(p);
    releaseTargets();
    if (shadowFbo_) DeleteFramebuffers(1, &shadowFbo_);
    if (shadowTex_) DeleteTextures(1, &shadowTex_);
    for (GLuint p : {downsampleProgram_, blurProgram_, compositeProgram_, aoProgram_})
      if (p) DeleteProgram(p);
    if (fullscreenVao_) DeleteVertexArrays(1, &fullscreenVao_);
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

    const std::string fragment = std::string(kFragmentSource) + kSunShadowGlsl + kFragmentBody;
    const GLuint vs = compileShader(kVertexShader, kVertexSource);
    const GLuint fs = compileShader(kFragmentShader, fragment.c_str());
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
    base_.find(program_);
    uAlphaCutoff_ = GetUniformLocation(program_, "uAlphaCutoff");
    uLit_ = GetUniformLocation(program_, "uLit");
    uMaterial_ = GetUniformLocation(program_, "uMaterial");
    UseProgram(program_);
    Uniform1i(GetUniformLocation(program_, "uTexture"), 0);
    Uniform1i(base_.shadowMap, kShadowTextureUnit);  // (never the unit of a plain texture: the two kinds must not share one)

    downsampleProgram_ = linkProgram(kFullscreenVertexSource, kDownsampleSource);
    blurProgram_ = linkProgram(kFullscreenVertexSource, kBlurSource);
    compositeProgram_ = linkProgram(kFullscreenVertexSource, kCompositeSource);
    aoProgram_ = linkProgram(kFullscreenVertexSource, kAmbientOcclusionSource);
    if (!downsampleProgram_ || !blurProgram_ || !compositeProgram_ || !aoProgram_) return false;
    UseProgram(compositeProgram_);
    Uniform1i(GetUniformLocation(compositeProgram_, "uScene"), 0);
    Uniform1i(GetUniformLocation(compositeProgram_, "uBlurred"), 1);
    Uniform1i(GetUniformLocation(compositeProgram_, "uBloom"), 2);
    Uniform1i(GetUniformLocation(compositeProgram_, "uDepth"), 3);
    Uniform1i(GetUniformLocation(compositeProgram_, "uAO"), 4);
    GenVertexArrays(1, &fullscreenVao_);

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
    if (!particles_.init()) std::fprintf(stderr, "[Render] GPU particles are not available on this graphics driver\n");
    return true;
  }

  // ---- GPU particles
  ParticleBufferHandle createParticleBuffer(std::uint32_t capacity) override { return particles_.create(capacity); }
  void destroyParticleBuffer(ParticleBufferHandle buffer) override { particles_.destroy(buffer); }
  void resetParticles(ParticleBufferHandle buffer) override { particles_.reset(buffer); }
  std::vector<ParticleState> readParticles(ParticleBufferHandle buffer) override { return particles_.read(buffer); }

  void simulateParticles(ParticleBufferHandle buffer, const ParticleSimParams& params) override {
    GLParticles::SceneView scene;
    if (params.collision == ParticleCollision::SceneDepth) {
      wantSceneDepth_ = true;  // this frame is drawn into the scene target, so its depth can be read next frame
      if (lastFrameHadDepth_ && sceneDepth_) {
        scene.depthTexture = sceneDepth_;
        scene.viewProjection = lastViewProjection_;
        scene.invViewProjection = glm::inverse(lastViewProjection_);
        scene.cameraPosition = lastEye_;
      }
    }
    particles_.simulate(buffer, params, scene);
  }

  void submitParticles(ParticleBufferHandle buffer, const ParticleDrawParams& params) override {
    if (!buffer.valid()) return;
    if (params.canvas) {  // 2D: in the overlay, in submit order
      OverlayCommand c;
      c.particles = static_cast<int>(particleDraws_.size());
      overlayCommands_.push_back(c);
    }
    particleDraws_.push_back({buffer, params});
  }

  GLParticles::DrawView particleView() const {
    GLParticles::DrawView v;
    v.viewProjection = viewProjection_;
    // the first two rows of the view-projection matrix point along the camera's right and up
    v.cameraRight = glm::normalize(glm::vec3{viewProjection_[0][0], viewProjection_[1][0], viewProjection_[2][0]});
    v.cameraUp = glm::normalize(glm::vec3{viewProjection_[0][1], viewProjection_[1][1], viewProjection_[2][1]});
    v.cameraPosition = eye_;
    v.framebufferSize = glm::vec2{static_cast<float>(frameWidth_), static_cast<float>(frameHeight_)};
    return v;
  }

  void drawParticles(const std::pair<ParticleBufferHandle, ParticleDrawParams>& draw) {
    GLParticles::DrawView v = particleView();
    const std::uint32_t tex = draw.second.texture;
    v.texture = tex != 0 && tex <= textures_.size() ? textures_[tex - 1] : whiteTexture_;
    particles_.draw(draw.first, draw.second, v);
    ++drawCalls_;
  }

  GLuint linkProgram(const char* vsSource, const char* fsSource, std::string* errorOut = nullptr) {
    const GLuint vs = compileShader(kVertexShader, vsSource, errorOut);
    const GLuint fs = vs ? compileShader(kFragmentShader, fsSource, errorOut) : 0;
    if (!vs || !fs) {
      if (vs) DeleteShader(vs);
      return 0;
    }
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
      if (errorOut) *errorOut = log;
      else std::fprintf(stderr, "[Render] shader link error:\n%s\n", log);
      DeleteProgram(program);
      return 0;
    }
    return program;
  }

  // ---- materials made in the material editor (material_gl.h makes the shader text)
  GLMaterial* materialOf(MaterialHandle h) {
    if (!h.valid() || h.id > materials_.size() || !materials_[h.id - 1].used) return nullptr;
    return &materials_[h.id - 1];
  }

  static void releaseMaterial(GLMaterial& m) {
    if (m.program) DeleteProgram(m.program);
    if (m.canvasProgram) DeleteProgram(m.canvasProgram);
    m = GLMaterial{};
  }

  bool buildMaterial(GLMaterial& m, const MaterialProgram& program, std::span<const TextureHandle> textures, std::string* error) {
    auto fail = [&](const std::string& why) {
      if (error) *error = why;
      return false;
    };
    if (const std::string problem = checkMaterial(program); !problem.empty()) return fail(problem);
    if (program.textures.size() > static_cast<std::size_t>(kMaxMaterialTextures))
      return fail("too many textures in one material (at most " + std::to_string(kMaxMaterialTextures) + ")");
    if (program.params.size() > static_cast<std::size_t>(kMaxMaterialParams))
      return fail("too many parameters in one material (at most " + std::to_string(kMaxMaterialParams) + ")");
    std::string log;
    const GLuint made = linkProgram(kVertexSource, materialSceneFragment(program).c_str(), &log);
    if (!made) return fail(log.empty() ? std::string("the shader could not be made") : log);
    m.used = true;
    m.source = program;
    m.program = made;
    m.u.find(made);
    m.uEye = GetUniformLocation(made, "uEye");
    m.uTime = GetUniformLocation(made, "uTime");
    m.uOpacityClip = GetUniformLocation(made, "uOpacityClip");
    m.uParams = GetUniformLocation(made, "uParams");
    m.uShowUnlit = GetUniformLocation(made, "uShowUnlit");
    m.params.clear();
    for (const MatParam& p : program.params) m.params.push_back(p.value);
    m.textures.clear();
    UseProgram(made);
    for (std::size_t i = 0; i < program.textures.size(); ++i) {
      const TextureHandle t = i < textures.size() ? textures[i] : TextureHandle{};
      m.textures.push_back(t.valid() && t.id <= textures_.size() ? textures_[t.id - 1] : whiteTexture_);
      Uniform1i(GetUniformLocation(made, ("uTex" + std::to_string(i)).c_str()), static_cast<GLint>(i));
    }
    Uniform1i(GetUniformLocation(made, "uItemTex"), kMaxMaterialTextures);  // the drawn thing's own picture
    Uniform1i(m.u.shadowMap, kShadowTextureUnit);
    currentProgram_ = made;
    return true;
  }

  MaterialHandle createMaterial(const MaterialProgram& program, std::span<const TextureHandle> textures, std::string* error) override {
    GLMaterial m;
    if (!buildMaterial(m, program, textures, error)) return {};
    for (std::size_t i = 0; i < materials_.size(); ++i) {
      if (materials_[i].used) continue;
      materials_[i] = std::move(m);
      return MaterialHandle{static_cast<std::uint32_t>(i + 1)};
    }
    materials_.push_back(std::move(m));
    return MaterialHandle{static_cast<std::uint32_t>(materials_.size())};
  }

  bool updateMaterial(MaterialHandle material, const MaterialProgram& program, std::span<const TextureHandle> textures, std::string* error) override {
    GLMaterial* old = materialOf(material);
    if (!old) {
      if (error) *error = "no such material";
      return false;
    }
    GLMaterial m;
    if (!buildMaterial(m, program, textures, error)) return false;
    // parameters keep the values they were given, where name and kind are still the same
    for (std::size_t i = 0; i < program.params.size(); ++i)
      for (std::size_t k = 0; k < old->source.params.size() && k < old->params.size(); ++k)
        if (old->source.params[k].name == program.params[i].name && old->source.params[k].type == program.params[i].type &&
            old->source.params[k].value == program.params[i].value)
          m.params[i] = old->params[k];
    releaseMaterial(*old);
    *old = std::move(m);
    return true;
  }

  void destroyMaterial(MaterialHandle material) override {
    if (GLMaterial* m = materialOf(material)) releaseMaterial(*m);
  }

  void setMaterialParam(MaterialHandle material, int index, glm::vec4 value) override {
    GLMaterial* m = materialOf(material);
    if (m && index >= 0 && index < static_cast<int>(m->params.size())) m->params[static_cast<std::size_t>(index)] = value;
  }

  void setTime(float seconds) override { time_ = seconds; }

  // The 2D version of a material's shader, made the first time it is drawn on the canvas.
  bool canvasProgramOf(GLMaterial& m) {
    if (m.canvasTried) return m.canvasProgram != 0;
    m.canvasTried = true;
    std::string log;
    m.canvasProgram = linkProgram(kOverlayVertexSource, materialCanvasFragment(m.source).c_str(), &log);
    if (!m.canvasProgram) {
      std::fprintf(stderr, "[Render] a material could not be made for 2D:\n%s\n", log.c_str());
      return false;
    }
    m.cScreen = GetUniformLocation(m.canvasProgram, "uScreen");
    m.cToCanvas = GetUniformLocation(m.canvasProgram, "uToCanvas");
    m.cTime = GetUniformLocation(m.canvasProgram, "uTime");
    m.cOpacityClip = GetUniformLocation(m.canvasProgram, "uOpacityClip");
    m.cParams = GetUniformLocation(m.canvasProgram, "uParams");
    UseProgram(m.canvasProgram);
    for (std::size_t i = 0; i < m.textures.size(); ++i)
      Uniform1i(GetUniformLocation(m.canvasProgram, ("uTex" + std::to_string(i)).c_str()), static_cast<GLint>(i));
    Uniform1i(GetUniformLocation(m.canvasProgram, "uItemTex"), kMaxMaterialTextures);
    return true;
  }

  // The material's pictures on texture units 0.., the drawn thing's own picture on the unit after them.
  void bindMaterialTextures(const GLMaterial& m, TextureHandle own) {
    ActiveTexture(kTexture0 + static_cast<GLenum>(kMaxMaterialTextures));
    BindTexture(kTexture2D, own.valid() && own.id <= textures_.size() ? textures_[own.id - 1] : whiteTexture_);
    for (std::size_t i = m.textures.size(); i-- > 0;) {
      ActiveTexture(kTexture0 + static_cast<GLenum>(i));
      BindTexture(kTexture2D, m.textures[i]);
    }
    ActiveTexture(kTexture0);
  }

  // ---- pictures drawn off screen
  struct Preview {
    GLuint fbo = 0, color = 0, depth = 0;
    int w = 0, h = 0;
  };

  static void releasePreview(Preview& p) {
    if (p.fbo) DeleteFramebuffers(1, &p.fbo);
    if (p.color) DeleteTextures(1, &p.color);
    if (p.depth) DeleteTextures(1, &p.depth);
    p = Preview{};
  }

  Preview* previewOf(PreviewHandle h) {
    if (!h.valid() || h.id > previews_.size() || !previews_[h.id - 1].fbo) return nullptr;
    return &previews_[h.id - 1];
  }

  PreviewHandle createPreview(int width, int height) override {
    Preview p;
    p.w = std::clamp(width, 1, 4096);
    p.h = std::clamp(height, 1, 4096);
    p.color = makeTexture(p.w, p.h, kRGBA8, kRGBA, kUnsignedByte, kLinear);
    p.depth = makeTexture(p.w, p.h, kDepthComponent24, kDepthComponent, kUnsignedInt, kNearest);
    GenFramebuffers(1, &p.fbo);
    BindFramebuffer(kFramebuffer, p.fbo);
    FramebufferTexture2D(kFramebuffer, kColorAttachment0, kTexture2D, p.color, 0);
    FramebufferTexture2D(kFramebuffer, kDepthAttachment, kTexture2D, p.depth, 0);
    const bool ok = CheckFramebufferStatus(kFramebuffer) == kFramebufferComplete;
    BindFramebuffer(kFramebuffer, 0);
    if (!ok) {
      releasePreview(p);
      return {};
    }
    for (std::size_t i = 0; i < previews_.size(); ++i) {
      if (previews_[i].fbo) continue;
      previews_[i] = p;
      return PreviewHandle{static_cast<std::uint32_t>(i + 1)};
    }
    previews_.push_back(p);
    return PreviewHandle{static_cast<std::uint32_t>(previews_.size())};
  }

  void destroyPreview(PreviewHandle preview) override {
    if (Preview* p = previewOf(preview)) releasePreview(*p);
  }

  std::uint64_t previewTextureId(PreviewHandle preview) const override {
    if (!preview.valid() || preview.id > previews_.size()) return 0;
    return previews_[preview.id - 1].color;
  }

  void drawPreview(PreviewHandle preview, const PreviewScene& scene) override {
    Preview* p = previewOf(preview);
    if (!p) return;
    // the frame's own state waits while the picture is drawn with the preview's camera and lights
    const glm::mat4 keptViewProjection = viewProjection_;
    const SceneLights keptLights = lights_;
    const PostProcessSettings keptPost = post_;
    const glm::vec3 keptEye = eye_;
    const glm::vec4 keptClear = clearColor_;
    viewProjection_ = scene.viewProjection;
    lights_ = scene.lights;
    post_ = PostProcessSettings{};
    eye_ = scene.eye;
    clearColor_ = scene.clearColor;
    showUnlit_ = scene.unlit;

    BindFramebuffer(kFramebuffer, p->fbo);
    Viewport(0, 0, p->w, p->h);
    ClearColor(scene.clearColor.r, scene.clearColor.g, scene.clearColor.b, scene.clearColor.a);
    DepthMask(kTrue);
    Disable(kScissorTest);
    Clear(kColorBufferBit | kDepthBufferBit);
    const std::uint32_t calls = drawCalls_;
    drawItems(scene.items);
    drawCalls_ = calls;  // (not part of the frame's count)
    Disable(kBlend);
    DepthMask(kTrue);
    BindVertexArray(0);
    BindFramebuffer(kFramebuffer, 0);
    Viewport(0, 0, frameWidth_, frameHeight_);

    viewProjection_ = keptViewProjection;
    lights_ = keptLights;
    post_ = keptPost;
    eye_ = keptEye;
    clearColor_ = keptClear;
    showUnlit_ = false;
    ++uniformPass_;  // what the frame draws next gets the frame's own camera and lights again
  }

  std::vector<std::uint8_t> readPreview(PreviewHandle preview) override {
    Preview* p = previewOf(preview);
    if (!p) return {};
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(p->w) * static_cast<std::size_t>(p->h) * 4);
    BindFramebuffer(kFramebuffer, p->fbo);
    PixelStorei(kPackAlignment, 1);
    ReadPixels(0, 0, p->w, p->h, kRGBA, kUnsignedByte, pixels.data());
    BindFramebuffer(kFramebuffer, 0);
    const std::size_t row = static_cast<std::size_t>(p->w) * 4;
    std::vector<std::uint8_t> tmp(row);
    for (int y = 0; y < p->h / 2; ++y) {  // OpenGL gives rows bottom-to-top
      std::uint8_t* a = pixels.data() + row * static_cast<std::size_t>(y);
      std::uint8_t* b = pixels.data() + row * static_cast<std::size_t>(p->h - 1 - y);
      std::memcpy(tmp.data(), a, row);
      std::memcpy(a, b, row);
      std::memcpy(b, tmp.data(), row);
    }
    return pixels;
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
    c.material = batch.material;
    c.materialSpace = batch.materialSpace;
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

  std::uint64_t uiTextureId(TextureHandle texture) const override {
    if (!texture.valid() || texture.id > textures_.size()) return 0;
    return textures_[texture.id - 1];  // the OpenGL backend of ImGui takes the GL texture name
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
    lights_ = SceneLights{};  // each frame starts with the built-in sun and sky
    post_ = PostProcessSettings{};
    overlayVertices_.clear();
    overlayIndices_.clear();
    overlayCommands_.clear();
    particleDraws_.clear();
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

  void setLights(const SceneLights& lights) override { lights_ = lights; }

  // The camera, the haze color and the lights, for the program that is in use (the built-in one or a material's).
  void uploadSceneUniforms(const SceneUniforms& u) {
    UniformMatrix4fv(u.viewProjection, 1, kFalse, glm::value_ptr(viewProjection_));
    Uniform3f(u.fogColor, clearColor_.r, clearColor_.g, clearColor_.b);
    // the post process light settings tint and scale the scene's lights
    const glm::vec3 sunMul = post_.sunColor * post_.sunIntensity;
    const glm::vec3 ambMul = post_.ambientColor * post_.ambientIntensity;
    const glm::vec3 sun = lights_.sunColor * sunMul;
    const glm::vec3 sky = lights_.skyColor * ambMul, ground = lights_.groundColor * ambMul;
    const glm::vec3 dir = glm::length(lights_.sunDirection) > 1e-4f ? glm::normalize(lights_.sunDirection) : glm::vec3{0, 1, 0};
    Uniform3fv(u.sun, 1, glm::value_ptr(sun));
    Uniform3fv(u.sunDir, 1, glm::value_ptr(dir));
    Uniform3fv(u.sky, 1, glm::value_ptr(sky));
    Uniform3fv(u.ground, 1, glm::value_ptr(ground));
    const std::size_t n = std::min(lights_.locals.size(), kMaxLocalLights);
    std::array<glm::vec3, kMaxLocalLights> pos{}, col{}, ldir{};
    std::array<glm::vec4, kMaxLocalLights> prm{};
    for (std::size_t i = 0; i < n; ++i) {
      const LocalLight& l = lights_.locals[i];
      pos[i] = l.position;
      col[i] = l.color * sunMul;  // placed lights follow the volume's light tint too
      ldir[i] = glm::length(l.direction) > 1e-4f ? glm::normalize(l.direction) : glm::vec3{0, -1, 0};
      prm[i] = {std::max(l.range, 0.01f), l.cosInner, l.cosOuter, l.spot ? 1.0f : 0.0f};
    }
    Uniform1i(u.lightCount, static_cast<GLint>(n));
    if (n > 0) {
      Uniform3fv(u.lightPos, static_cast<GLsizei>(n), glm::value_ptr(pos[0]));
      Uniform3fv(u.lightColor, static_cast<GLsizei>(n), glm::value_ptr(col[0]));
      Uniform3fv(u.lightDir, static_cast<GLsizei>(n), glm::value_ptr(ldir[0]));
      Uniform4fv(u.lightParams, static_cast<GLsizei>(n), glm::value_ptr(prm[0]));
    }
    // the sun's shadows: only while the frame's own picture is drawn, after its shadow map was made
    const bool shadows = shadowActive_ && lights_.sunShadows;
    const float shadow[4] = {shadows ? std::clamp(lights_.shadowStrength, 0.0f, 1.0f) : 0.0f, 1.0f / static_cast<float>(kShadowMapSize),
                             std::clamp(lights_.shadowSoftness, 0.0f, 8.0f), shadowTexelMeters_};
    Uniform4fv(u.shadowParams, 1, shadow);
    UniformMatrix4fv(u.shadowMatrix, 1, kFalse, glm::value_ptr(shadowMatrix_));
  }

  // ---- the sun's shadows: a picture of how far the sun's light gets (a shadow map), made before the frame is drawn
  static constexpr int kShadowMapSize = 2048;

  bool ensureShadowMap() {
    if (shadowFbo_) return shadowOk_;
    GenTextures(1, &shadowTex_);
    BindTexture(kTexture2D, shadowTex_);
    TexImage2D(kTexture2D, 0, static_cast<GLint>(kDepthComponent24), kShadowMapSize, kShadowMapSize, 0, kDepthComponent, kUnsignedInt, nullptr);
    // with the comparison on, the graphics card answers "lit or not" and blends the four nearest answers
    TexParameteri(kTexture2D, kTextureMinFilter, static_cast<GLint>(kLinear));
    TexParameteri(kTexture2D, kTextureMagFilter, static_cast<GLint>(kLinear));
    TexParameteri(kTexture2D, kTextureWrapS, static_cast<GLint>(kClampToEdge));
    TexParameteri(kTexture2D, kTextureWrapT, static_cast<GLint>(kClampToEdge));
    TexParameteri(kTexture2D, kTextureCompareMode, static_cast<GLint>(kCompareRefToTexture));
    TexParameteri(kTexture2D, kTextureCompareFunc, static_cast<GLint>(kLequal));
    GenFramebuffers(1, &shadowFbo_);
    BindFramebuffer(kFramebuffer, shadowFbo_);
    FramebufferTexture2D(kFramebuffer, kDepthAttachment, kTexture2D, shadowTex_, 0);
    DrawBuffer(kNone);  // depth only
    ReadBuffer(kNone);
    shadowOk_ = CheckFramebufferStatus(kFramebuffer) == kFramebufferComplete;
    BindFramebuffer(kFramebuffer, 0);
    if (!shadowOk_) std::fprintf(stderr, "[Render] the shadow map is not available; drawing without shadows\n");
    return shadowOk_;
  }

  // Solid things that are lit cast shadows; paper sprites, the ground and see-through things do not.
  bool castsShadow(const DrawItem& item) {
    if (const GLMaterial* m = materialOf(item.graph)) return m->source.blend == MatBlend::Opaque || m->source.blend == MatBlend::Masked;
    return item.lit && item.blend == BlendMode::Cutout;
  }

  // Draws the frame's shadow casters as the sun sees them. Afterwards shadowActive_ says whether
  // the frame has shadows. The casters are drawn with their own shaders (only the depth is kept),
  // so a material that cuts holes (Masked) casts a shadow with the same holes.
  void drawShadowMap() {
    shadowActive_ = false;
    if (!lights_.sunShadows || lights_.shadowStrength <= 0.0f) return;
    if (std::none_of(items_.begin(), items_.end(), [this](const DrawItem& i) { return castsShadow(i); })) return;
    if (!ensureShadowMap()) return;
    const glm::vec3 toSun = glm::length(lights_.sunDirection) > 1e-4f ? glm::normalize(lights_.sunDirection) : glm::vec3{0, 1, 0};
    const float reach = std::clamp(lights_.shadowDistance, 2.0f, 500.0f);
    const glm::vec3 right = glm::normalize(glm::cross(std::abs(toSun.y) > 0.99f ? glm::vec3{0, 0, 1} : glm::vec3{0, 1, 0}, toSun));
    const glm::vec3 up = glm::cross(toSun, right);
    // the map's texels stay at the same places in the world while the camera moves (no shimmering edges)
    const float texel = 2.0f * reach / static_cast<float>(kShadowMapSize);
    glm::vec3 middle = lights_.shadowFocus;
    const float mx = glm::dot(middle, right), my = glm::dot(middle, up);
    middle += right * (std::floor(mx / texel) * texel - mx) + up * (std::floor(my / texel) * texel - my);
    const float behind = reach + 40.0f, beyond = reach + 10.0f;  // room for tall things toward the sun
    const glm::mat4 lightViewProjection =
        glm::ortho(-reach, reach, -reach, reach, 0.0f, behind + beyond) * glm::lookAt(middle + toSun * behind, middle, up);
    shadowMatrix_ = glm::translate(glm::mat4{1.0f}, glm::vec3{0.5f}) * glm::scale(glm::mat4{1.0f}, glm::vec3{0.5f}) * lightViewProjection;
    shadowTexelMeters_ = texel;

    BindFramebuffer(kFramebuffer, shadowFbo_);
    Viewport(0, 0, kShadowMapSize, kShadowMapSize);
    Disable(kScissorTest);
    Enable(kDepthTest);
    DepthFunc(kLequal);
    DepthMask(kTrue);
    Clear(kDepthBufferBit);
    Disable(kBlend);
    Disable(kCullFace);
    Enable(kPolygonOffsetFill);  // pushed a little away from the sun, more on slopes: surfaces do not shade themselves
    PolygonOffset(2.0f, 4.0f);
    ActiveTexture(kTexture0 + static_cast<GLenum>(kShadowTextureUnit));
    BindTexture(kTexture2D, 0);  // (the map is not read while it is drawn)
    ActiveTexture(kTexture0);
    const glm::mat4 keptViewProjection = viewProjection_;
    viewProjection_ = lightViewProjection;
    ++uniformPass_;
    UseProgram(program_);
    currentProgram_ = program_;
    uploadSceneUniforms(base_);
    Uniform1f(uAlphaCutoff_, 0.5f);
    const std::uint32_t calls = drawCalls_;
    for (const DrawItem& item : items_)
      if (castsShadow(item)) draw(item);
    drawCalls_ = calls;  // (the frame's count is of what is seen)
    Disable(kPolygonOffsetFill);
    viewProjection_ = keptViewProjection;
    BindFramebuffer(kFramebuffer, 0);
    Viewport(0, 0, frameWidth_, frameHeight_);
    shadowActive_ = true;
  }

  // An item drawn after the solid ones, mixed over what is behind it.
  bool seeThrough(const DrawItem& item) {
    if (const GLMaterial* m = materialOf(item.graph)) return m->source.blend == MatBlend::Translucent || m->source.blend == MatBlend::Additive;
    return item.blend == BlendMode::Alpha;
  }

  void useBaseProgram() {
    if (currentProgram_ == program_) return;
    UseProgram(program_);
    currentProgram_ = program_;
  }

  // Draws scene items into the bound target: the solid ones, then the see-through ones.
  void drawItems(std::span<const DrawItem> items) {
    ++uniformPass_;  // every program used below gets this pass's camera and lights once
    UseProgram(program_);
    currentProgram_ = program_;
    uploadSceneUniforms(base_);
    ActiveTexture(kTexture0 + static_cast<GLenum>(kShadowTextureUnit));
    BindTexture(kTexture2D, shadowActive_ ? shadowTex_ : 0);
    ActiveTexture(kTexture0);
    Enable(kDepthTest);
    DepthFunc(kLequal);
    Disable(kCullFace);  // paper quads are seen from both sides (mirroring flips them)
    Enable(kMultisample);

    // Pass 1: opaque / cut-out
    Disable(kBlend);
    DepthMask(kTrue);
    Uniform1f(uAlphaCutoff_, 0.5f);
    for (const DrawItem& item : items)
      if (!seeThrough(item)) draw(item);

    // Pass 2: see-through, does not write depth
    Enable(kBlend);
    BlendFunc(kSrcAlpha, kOneMinusSrcAlpha);
    DepthMask(kFalse);
    useBaseProgram();
    Uniform1f(uAlphaCutoff_, 0.0f);
    for (const DrawItem& item : items)
      if (seeThrough(item)) draw(item);
    useBaseProgram();
  }

  void setPostProcess(const PostProcessSettings& settings, glm::vec3 eye) override {
    post_ = settings;
    eye_ = eye;
  }

  void endFrame() override {
    // The scene goes into its own target when the picture is treated afterwards (post process), or
    // when particles want to bounce off what the camera sees (they read this frame's depth next frame).
    drawShadowMap();  // (only when the sun casts shadows)
    const bool passes = (needsPostPasses(post_) || wantSceneDepth_) && frameWidth_ >= 8 && frameHeight_ >= 8 && ensureTargets();
    if (passes) {
      BindFramebuffer(kFramebuffer, scene_.fbo);
      Viewport(0, 0, frameWidth_, frameHeight_);
      ClearColor(clearColor_.r, clearColor_.g, clearColor_.b, 1.0f);
      DepthMask(kTrue);
      Clear(kColorBufferBit | kDepthBufferBit);
    }
    drawItems(items_);  // pass 1: solid things, pass 2: see-through things

    // Pass 3: particles of the 3D scene (behind solid things they are hidden; they hide nothing)
    bool anyParticles = false;
    for (std::size_t i = 0; i < particleDraws_.size(); ++i) {
      if (particleDraws_[i].second.canvas) continue;
      drawParticles(particleDraws_[i]);
      anyParticles = true;
    }
    if (anyParticles) {
      BlendFunc(kSrcAlpha, kOneMinusSrcAlpha);
      ActiveTexture(kTexture0);
    }

    DepthMask(kTrue);
    if (passes) runPostPasses();
    drawOverlay();
    Disable(kBlend);
    BindVertexArray(0);
    lastFrameHadDepth_ = passes;
    lastViewProjection_ = viewProjection_;
    lastEye_ = eye_;
    wantSceneDepth_ = false;
    shadowActive_ = false;  // (pictures drawn off screen between frames have no shadows)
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
      if (c.particles >= 0) {
        // 2D particles between the other overlay batches: draw them, then put the overlay state back
        Disable(kScissorTest);
        drawParticles(particleDraws_[static_cast<std::size_t>(c.particles)]);
        BlendFunc(kSrcAlpha, kOneMinusSrcAlpha);
        UseProgram(overlayProgram_);
        BindVertexArray(overlayVao_);
        ActiveTexture(kTexture0);
        Enable(kScissorTest);
        continue;
      }
      const float x0 = std::max(0.0f, c.clip.x), y0 = std::max(0.0f, c.clip.y);
      const float x1 = std::min(static_cast<float>(frameWidth_), c.clip.x + c.clip.w);
      const float y1 = std::min(static_cast<float>(frameHeight_), c.clip.y + c.clip.h);
      if (x1 <= x0 || y1 <= y0) continue;
      Scissor(static_cast<GLint>(x0), static_cast<GLint>(frameHeight_ - y1), static_cast<GLsizei>(x1 - x0),
              static_cast<GLsizei>(y1 - y0));
      // a 2D thing with a material from the material editor: that material's 2D shader draws it
      GLMaterial* mat = materialOf(c.material);
      if (mat && canvasProgramOf(*mat)) {
        UseProgram(mat->canvasProgram);
        Uniform2fv(mat->cScreen, 1, glm::value_ptr(glm::vec2(frameWidth_, frameHeight_)));
        UniformMatrix3fv(mat->cToCanvas, 1, kFalse, glm::value_ptr(c.materialSpace));
        Uniform1f(mat->cTime, time_);
        Uniform1f(mat->cOpacityClip, mat->source.opacityClip);
        if (!mat->params.empty()) Uniform4fv(mat->cParams, static_cast<GLsizei>(mat->params.size()), glm::value_ptr(mat->params[0]));
        bindMaterialTextures(*mat, c.texture);
        const bool additive = mat->source.blend == MatBlend::Additive;
        if (additive) BlendFunc(kSrcAlpha, kOne);
        DrawElements(kTriangles, static_cast<GLsizei>(c.indexCount), kUnsignedInt, reinterpret_cast<const void*>(c.firstIndex * 4));
        if (additive) BlendFunc(kSrcAlpha, kOneMinusSrcAlpha);
        ++drawCalls_;
        UseProgram(overlayProgram_);
        continue;
      }
      const GLuint tex = (c.texture.valid() && c.texture.id <= textures_.size()) ? textures_[c.texture.id - 1]
                                                                                   : whiteTexture_;
      BindTexture(kTexture2D, tex);
      Uniform1i(uAlphaOnly_, c.alphaOnly ? 1 : 0);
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
  // ---- post process targets: the scene is drawn into sceneColor_/sceneDepth_, then blurred
  // copies are made at half size (depth of field) and quarter size (bloom), then put together.
  struct Target {
    GLuint fbo = 0, tex = 0;
    int w = 0, h = 0;
  };

  static GLuint makeTexture(int w, int h, GLenum internal, GLenum format, GLenum type, GLenum filter) {
    GLuint t = 0;
    GenTextures(1, &t);
    BindTexture(kTexture2D, t);
    TexImage2D(kTexture2D, 0, static_cast<GLint>(internal), w, h, 0, format, type, nullptr);
    TexParameteri(kTexture2D, kTextureMinFilter, static_cast<GLint>(filter));
    TexParameteri(kTexture2D, kTextureMagFilter, static_cast<GLint>(filter));
    TexParameteri(kTexture2D, kTextureWrapS, static_cast<GLint>(kClampToEdge));
    TexParameteri(kTexture2D, kTextureWrapT, static_cast<GLint>(kClampToEdge));
    return t;
  }

  static Target makeTarget(int w, int h) {
    Target t;
    t.w = std::max(w, 1);
    t.h = std::max(h, 1);
    t.tex = makeTexture(t.w, t.h, kRGBA16F, kRGBA, kHalfFloat, kLinear);
    GenFramebuffers(1, &t.fbo);
    BindFramebuffer(kFramebuffer, t.fbo);
    FramebufferTexture2D(kFramebuffer, kColorAttachment0, kTexture2D, t.tex, 0);
    return t;
  }

  static void releaseTarget(Target& t) {
    if (t.fbo) DeleteFramebuffers(1, &t.fbo);
    if (t.tex) DeleteTextures(1, &t.tex);
    t = Target{};
  }

  void releaseTargets() {
    if (!loaded_) return;
    releaseTarget(scene_);
    if (sceneDepth_) DeleteTextures(1, &sceneDepth_);
    sceneDepth_ = 0;
    for (Target& t : half_) releaseTarget(t);
    for (Target& t : quarter_) releaseTarget(t);
    for (Target& t : ao_) releaseTarget(t);
  }

  bool ensureTargets() {
    if (scene_.fbo && scene_.w == frameWidth_ && scene_.h == frameHeight_) return targetsOk_;
    releaseTargets();
    scene_ = makeTarget(frameWidth_, frameHeight_);
    sceneDepth_ = makeTexture(frameWidth_, frameHeight_, kDepthComponent24, kDepthComponent, kUnsignedInt, kNearest);
    BindFramebuffer(kFramebuffer, scene_.fbo);
    FramebufferTexture2D(kFramebuffer, kDepthAttachment, kTexture2D, sceneDepth_, 0);
    targetsOk_ = CheckFramebufferStatus(kFramebuffer) == kFramebufferComplete;
    for (Target& t : half_) t = makeTarget(frameWidth_ / 2, frameHeight_ / 2);
    for (Target& t : quarter_) t = makeTarget(frameWidth_ / 4, frameHeight_ / 4);
    for (Target& t : ao_) t = makeTarget(frameWidth_ / 2, frameHeight_ / 2);
    BindFramebuffer(kFramebuffer, 0);
    if (!targetsOk_) std::fprintf(stderr, "[Render] post process targets are not available; drawing without them\n");
    return targetsOk_;
  }

  void fullscreen(const Target* into) {
    BindFramebuffer(kFramebuffer, into ? into->fbo : 0);
    if (into) Viewport(0, 0, into->w, into->h);
    else Viewport(0, 0, frameWidth_, frameHeight_);
    BindVertexArray(fullscreenVao_);
    DrawArrays(kTriangles, 0, 3);
  }

  void downsample(GLuint from, int fromW, int fromH, const Target& into, float threshold) {
    UseProgram(downsampleProgram_);
    Uniform1i(GetUniformLocation(downsampleProgram_, "uSource"), 0);
    const float texel[2] = {1.0f / static_cast<float>(fromW), 1.0f / static_cast<float>(fromH)};
    Uniform2fv(GetUniformLocation(downsampleProgram_, "uTexel"), 1, texel);
    Uniform1f(GetUniformLocation(downsampleProgram_, "uThreshold"), threshold);
    ActiveTexture(kTexture0);
    BindTexture(kTexture2D, from);
    fullscreen(&into);
  }

  // Blurs a[0] (using a[1] as the in-between) `rounds` times; the result is in a[0].
  void blur(std::array<Target, 2>& a, float radius, int rounds) {
    UseProgram(blurProgram_);
    Uniform1i(GetUniformLocation(blurProgram_, "uSource"), 0);
    const GLint step = GetUniformLocation(blurProgram_, "uStep");
    ActiveTexture(kTexture0);
    for (int i = 0; i < rounds; ++i) {
      const float r = radius * static_cast<float>(i + 1);
      const float h[2] = {r / static_cast<float>(a[0].w), 0.0f};
      Uniform2fv(step, 1, h);
      BindTexture(kTexture2D, a[0].tex);
      fullscreen(&a[1]);
      const float v[2] = {0.0f, r / static_cast<float>(a[0].h)};
      Uniform2fv(step, 1, v);
      BindTexture(kTexture2D, a[1].tex);
      fullscreen(&a[0]);
    }
  }

  void runPostPasses() {
    Disable(kDepthTest);
    Disable(kBlend);
    Disable(kMultisample);
    DepthMask(kFalse);
    const PostProcessSettings& p = post_;

    const float dof = std::max(p.dofAmount, p.tiltShift);
    downsample(scene_.tex, scene_.w, scene_.h, half_[0], -1.0f);
    if (dof > 0.0f) blur(half_, 0.8f + 1.6f * dof, 3);
    downsample(scene_.tex, scene_.w, scene_.h, quarter_[0], p.bloomIntensity > 0.0f ? p.bloomThreshold : 2.0f);
    if (p.bloomIntensity > 0.0f) blur(quarter_, 1.0f * std::max(p.bloomRadius, 0.1f), 3);

    const bool ao = p.aoIntensity > 0.0f;
    if (ao) {  // how open each spot is, from the depth picture; blurred so the sample pattern does not show
      UseProgram(aoProgram_);
      auto ua = [this](const char* name) { return GetUniformLocation(aoProgram_, name); };
      const glm::mat4 invViewProjection = glm::inverse(viewProjection_);
      UniformMatrix4fv(ua("uInvViewProjection"), 1, kFalse, glm::value_ptr(invViewProjection));
      UniformMatrix4fv(ua("uViewProjection"), 1, kFalse, glm::value_ptr(viewProjection_));
      Uniform3fv(ua("uEye"), 1, glm::value_ptr(eye_));
      Uniform1f(ua("uRadius"), std::clamp(p.aoRadius, 0.05f, 5.0f));
      Uniform1i(ua("uDepth"), 0);
      ActiveTexture(kTexture0);
      BindTexture(kTexture2D, sceneDepth_);
      fullscreen(&ao_[0]);
      blur(ao_, 1.0f, 1);
    }

    UseProgram(compositeProgram_);
    auto u = [this](const char* name) { return GetUniformLocation(compositeProgram_, name); };
    const glm::mat4 inv = glm::inverse(viewProjection_);
    UniformMatrix4fv(u("uInvViewProjection"), 1, kFalse, glm::value_ptr(inv));
    Uniform3fv(u("uEye"), 1, glm::value_ptr(eye_));
    Uniform1f(u("uFocusDistance"), p.focusDistance);
    Uniform1f(u("uFocusRange"), p.focusRange);
    Uniform1f(u("uDofAmount"), p.dofAmount);
    Uniform1f(u("uTiltShift"), p.tiltShift);
    Uniform1f(u("uBloomIntensity"), p.bloomIntensity);
    Uniform1f(u("uExposure"), p.exposure);
    Uniform1f(u("uContrast"), p.contrast);
    Uniform1f(u("uSaturation"), p.saturation);
    Uniform1f(u("uTemperature"), p.temperature);
    Uniform1f(u("uVignette"), p.vignette);
    Uniform3fv(u("uFilter"), 1, glm::value_ptr(p.colorFilter));
    Uniform1f(u("uAOIntensity"), ao ? std::clamp(p.aoIntensity, 0.0f, 2.0f) : 0.0f);
    Uniform1i(u("uTonemapper"), p.tonemapper);
    Uniform1f(u("uChromatic"), std::clamp(p.chromaticAberration, 0.0f, 2.0f));
    Uniform1f(u("uGrain"), std::clamp(p.filmGrain, 0.0f, 2.0f));
    Uniform1f(u("uTime"), time_);
    const GLuint inputs[5] = {scene_.tex, half_[0].tex, quarter_[0].tex, sceneDepth_, ao ? ao_[0].tex : whiteTexture_};
    for (int i = 4; i >= 0; --i) {
      ActiveTexture(kTexture0 + static_cast<GLenum>(i));
      BindTexture(kTexture2D, inputs[i]);
    }
    fullscreen(nullptr);
    ActiveTexture(kTexture0);
    Enable(kDepthTest);
    Enable(kMultisample);
    DepthMask(kTrue);
  }

  void draw(const DrawItem& item) {
    if (!item.mesh.valid() || item.mesh.id > meshes_.size()) return;
    const GLMesh& m = meshes_[item.mesh.id - 1];
    if (GLMaterial* mat = materialOf(item.graph)) {
      drawWithMaterial(item, m, *mat);
      return;
    }
    useBaseProgram();
    const GLuint tex = (item.texture.valid() && item.texture.id <= textures_.size())
                           ? textures_[item.texture.id - 1]
                           : 0;
    BindTexture(kTexture2D, tex);
    UniformMatrix4fv(base_.model, 1, kFalse, glm::value_ptr(item.model));
    Uniform2fv(base_.uvScale, 1, glm::value_ptr(item.uvScale));
    Uniform4fv(base_.tint, 1, glm::value_ptr(item.tint));
    Uniform1i(uLit_, item.lit ? 1 : 0);
    Uniform1i(uMaterial_, item.lit ? static_cast<int>(item.material) : 0);
    BindVertexArray(m.vao);
    DrawElements(kTriangles, m.indexCount, kUnsignedInt, nullptr);
    ++drawCalls_;
  }

  // An item that has a material from the material editor: that material's own shader draws it.
  void drawWithMaterial(const DrawItem& item, const GLMesh& mesh, GLMaterial& mat) {
    if (currentProgram_ != mat.program) {
      UseProgram(mat.program);
      currentProgram_ = mat.program;
    }
    if (mat.uniformsFor != uniformPass_) {  // once per pass and material: camera, lights, time, parameters
      mat.uniformsFor = uniformPass_;
      uploadSceneUniforms(mat.u);
      Uniform3fv(mat.uEye, 1, glm::value_ptr(eye_));
      Uniform1f(mat.uTime, time_);
      Uniform1f(mat.uOpacityClip, mat.source.opacityClip);
      Uniform1i(mat.uShowUnlit, showUnlit_ ? 1 : 0);
      if (!mat.params.empty()) Uniform4fv(mat.uParams, static_cast<GLsizei>(mat.params.size()), glm::value_ptr(mat.params[0]));
    }
    bindMaterialTextures(mat, item.texture);
    UniformMatrix4fv(mat.u.model, 1, kFalse, glm::value_ptr(item.model));
    Uniform2fv(mat.u.uvScale, 1, glm::value_ptr(item.uvScale));
    Uniform4fv(mat.u.tint, 1, glm::value_ptr(item.tint));
    const bool additive = mat.source.blend == MatBlend::Additive;
    if (additive) BlendFunc(kSrcAlpha, kOne);
    BindVertexArray(mesh.vao);
    DrawElements(kTriangles, mesh.indexCount, kUnsignedInt, nullptr);
    if (additive) BlendFunc(kSrcAlpha, kOneMinusSrcAlpha);
    ++drawCalls_;
  }

  bool loaded_ = false;
  GLuint program_ = 0;         // the built-in shader for scene items
  GLuint currentProgram_ = 0;  // the one in use while scene items are drawn
  SceneUniforms base_;
  GLint uAlphaCutoff_ = -1, uLit_ = -1, uMaterial_ = -1;
  std::vector<GLMaterial> materials_;  // MaterialHandle.id - 1
  std::vector<Preview> previews_;      // PreviewHandle.id - 1
  std::uint64_t uniformPass_ = 0;      // counts drawItems() runs (see GLMaterial::uniformsFor)
  float time_ = 0.0f;
  bool showUnlit_ = false;
  SceneLights lights_;
  PostProcessSettings post_;
  glm::vec3 eye_{0.0f};
  GLuint downsampleProgram_ = 0, blurProgram_ = 0, compositeProgram_ = 0, aoProgram_ = 0, fullscreenVao_ = 0;
  Target scene_;
  GLuint sceneDepth_ = 0;
  bool targetsOk_ = false;
  std::array<Target, 2> half_{}, quarter_{}, ao_{};
  GLuint shadowFbo_ = 0, shadowTex_ = 0;  // the sun's shadow map (made the first time a sun casts shadows)
  bool shadowOk_ = false;
  bool shadowActive_ = false;             // this frame has a shadow map and its picture is being drawn
  glm::mat4 shadowMatrix_{1.0f};          // world -> shadow map
  float shadowTexelMeters_ = 0.03f;
  std::vector<GLMesh> meshes_;
  std::vector<GLuint> textures_;
  std::vector<DrawItem> items_;
  std::vector<bool> mipmapped_;
  struct OverlayCommand {
    std::size_t firstIndex = 0, indexCount = 0;
    TextureHandle texture;
    Rect clip;
    bool alphaOnly = false;
    int particles = -1;  // >= 0: not triangles but an entry of particleDraws_ (2D particles)
    MaterialHandle material;
    glm::mat3 materialSpace{1.0f};
  };
  GLParticles particles_;
  std::vector<std::pair<ParticleBufferHandle, ParticleDrawParams>> particleDraws_;
  bool wantSceneDepth_ = false, lastFrameHadDepth_ = false;
  glm::mat4 lastViewProjection_{1.0f};
  glm::vec3 lastEye_{0.0f};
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
