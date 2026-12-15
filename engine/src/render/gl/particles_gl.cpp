// GPU particles on OpenGL 3.3 (see particles_gl.h).
//
// The simulation shader below does the same as simulateParticlesCpu (render/particles_cpu.cpp),
// line for line. When one changes, change the other: the test "GPU matches the CPU" compares them.

#include "particles_gl.h"

#include <cstdio>
#include <cstring>

#include <glm/gtc/type_ptr.hpp>

namespace devibe::render {
namespace {

using namespace devibe::gl;

constexpr int kFloatsPerParticle = 12;
constexpr GLsizei kStride = kFloatsPerParticle * static_cast<GLsizei>(sizeof(float));

constexpr const char* kSimVertex = R"(#version 330 core
layout(location = 0) in vec4 aPosAge;    // position, age
layout(location = 1) in vec4 aVelLife;   // velocity, life
layout(location = 2) in vec4 aMisc;      // seed, size, rotation, spin
out vec4 oPosAge;
out vec4 oVelLife;
out vec4 oMisc;
uniform float uDt, uTime;
uniform int uSeed, uSpawnFirst, uSpawnCount, uCapacity;
uniform mat4 uEmitter;
uniform int uPlanar;
uniform int uShape;
uniform vec3 uShapeSize;
uniform float uRingInner;
uniform vec3 uDirection;
uniform float uSpread;
uniform vec2 uSpeed;
uniform float uRadialSpeed;
uniform vec2 uLife;
uniform vec2 uSize;
uniform float uRandomRotation;
uniform vec2 uSpin;
uniform vec3 uAcceleration;
uniform float uDrag;
uniform vec3 uNoise;     // strength, frequency, speed
uniform vec3 uCenter;
uniform vec4 uVortex;    // axis, strength
uniform float uAttraction;
uniform int uCollision;  // 0 none, 1 ground, 2 what the camera saw
uniform vec4 uGround;    // height, bounce, friction, up (+1 or -1)
uniform sampler2D uDepth;
uniform int uDepthValid;
uniform mat4 uViewProjection;
uniform mat4 uInvViewProjection;
uniform vec3 uCameraPos;

const float kTwoPi = 6.28318530718;

uint hashU(uint x) {
  x ^= x >> 16u;
  x *= 0x7feb352dU;
  x ^= x >> 15u;
  x *= 0x846ca68bU;
  x ^= x >> 16u;
  return x;
}
float rnd(inout uint state) {
  state = hashU(state);
  return float(state >> 8u) * (1.0 / 16777216.0);
}
vec3 curl1(vec3 p, float t) {
  return vec3(-1.1 * sin(p.y * 1.1 + 3.3) - cos(p.z + t * 1.1 + 2.1),
              -1.3 * sin(p.z * 1.3 + 1.7) - cos(p.x + t * 0.9 + 4.2),
              -1.2 * sin(p.x * 1.2 + 0.4) - cos(p.y + t));
}
vec3 curl(vec3 p, float t) { return curl1(p, t) + 0.5 * curl1(p * 2.03 + vec3(11.7), t * 1.7); }

vec3 sceneAt(vec2 uv) {
  float d = texture(uDepth, uv).r;
  vec4 w = uInvViewProjection * vec4(vec3(uv, d) * 2.0 - 1.0, 1.0);
  return w.xyz / w.w;
}

void main() {
  uint id = uint(gl_VertexID);
  uint first = uint(uSpawnFirst), capacity = uint(uCapacity);
  uint rel = id >= first ? id - first : id + capacity - first;
  vec3 pos = aPosAge.xyz;
  float age = aPosAge.w;
  vec3 vel = aVelLife.xyz;
  float life = aVelLife.w;
  float seed = aMisc.x, size = aMisc.y, rotation = aMisc.z, spin = aMisc.w;

  if (rel < uint(uSpawnCount)) {
    // ---- born in this step
    uint state = hashU(id * 747796405U + uint(uSeed) * 2891336453U + 1U);
    float u1 = rnd(state);
    float u2 = rnd(state);
    float u3 = rnd(state);
    vec3 local = vec3(0.0), outward = vec3(0.0);
    if (uPlanar == 1) {
      // 2D: everything in the XY plane
      float a = kTwoPi * u1;
      if (uShape == 1) {
        outward = vec3(cos(a), sin(a), 0.0);
        local = outward * (sqrt(u2) * uShapeSize.x);
      } else if (uShape == 2) {
        local = vec3((2.0 * u1 - 1.0) * uShapeSize.x, (2.0 * u2 - 1.0) * uShapeSize.y, 0.0);
        if (length(local) > 1e-6) outward = local / length(local);
      } else if (uShape == 3) {
        outward = vec3(cos(a), sin(a), 0.0);
        local = outward * (mix(uRingInner, 1.0, sqrt(u2)) * uShapeSize.x);
      } else if (uShape == 4) {
        local = vec3((2.0 * u1 - 1.0) * uShapeSize.x, 0.0, 0.0);
      }
    } else if (uShape == 1) {
      float z = 1.0 - 2.0 * u1;
      float r = sqrt(max(0.0, 1.0 - z * z));
      float a = kTwoPi * u2;
      outward = vec3(r * cos(a), z, r * sin(a));
      local = outward * (pow(u3, 1.0 / 3.0) * uShapeSize.x);
    } else if (uShape == 2) {
      local = (vec3(u1, u2, u3) * 2.0 - 1.0) * uShapeSize;
      float len = length(local);
      if (len > 1e-6) outward = local / len;
    } else if (uShape == 3) {
      float a = kTwoPi * u1;
      outward = vec3(cos(a), 0.0, sin(a));
      local = outward * (mix(uRingInner, 1.0, sqrt(u2)) * uShapeSize.x);
    } else if (uShape == 4) {
      local = vec3((2.0 * u1 - 1.0) * uShapeSize.x, 0.0, 0.0);
    }
    float u4 = rnd(state);
    float u5 = rnd(state);
    vec3 dir = dot(uDirection, uDirection) > 1e-12 ? normalize(uDirection) : vec3(0.0, 1.0, 0.0);
    if (uPlanar == 1) {
      float turn = (2.0 * u4 - 1.0) * uSpread;
      float c = cos(turn), si = sin(turn);
      dir = vec3(dir.x * c - dir.y * si, dir.x * si + dir.y * c, 0.0);
    } else if (uSpread > 0.0) {
      float cosT = mix(1.0, cos(uSpread), u4);
      float sinT = sqrt(max(0.0, 1.0 - cosT * cosT));
      float phi = kTwoPi * u5;
      vec3 up = abs(dir.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
      vec3 t1 = normalize(cross(up, dir));
      vec3 t2 = cross(dir, t1);
      dir = dir * cosT + (t1 * cos(phi) + t2 * sin(phi)) * sinT;
    }
    float u6 = rnd(state);
    vec3 v = dir * mix(uSpeed.x, uSpeed.y, u6) + outward * uRadialSpeed;
    pos = (uEmitter * vec4(local, 1.0)).xyz;
    vel = mat3(uEmitter) * v;
    float u7 = rnd(state);
    life = mix(uLife.x, uLife.y, u7);
    seed = rnd(state);
    float u9 = rnd(state);
    size = mix(uSize.x, uSize.y, u9);
    float u10 = rnd(state);
    rotation = (u10 * 2.0 - 1.0) * uRandomRotation;
    float u11 = rnd(state);
    spin = mix(uSpin.x, uSpin.y, u11);
    float sub = rnd(state) * uDt;
    pos += vel * sub;
    age = sub;
  } else if (life > 0.0 && age < life) {
    // ---- alive: forces, then move
    vec3 acc = uAcceleration;
    if (uNoise.x != 0.0) acc += curl(pos * uNoise.y, uTime * uNoise.z) * uNoise.x;
    if (uVortex.w != 0.0) {
      vec3 axis = dot(uVortex.xyz, uVortex.xyz) > 1e-12 ? normalize(uVortex.xyz) : vec3(0.0, 1.0, 0.0);
      vec3 r = pos - uCenter;
      vec3 radial = r - axis * dot(r, axis);
      acc += cross(axis, radial) * uVortex.w;
    }
    if (uAttraction != 0.0) {
      vec3 to = uCenter - pos;
      float d = length(to);
      if (d > 1e-4) acc += to / d * uAttraction;
    }
    if (uPlanar == 1) acc.z = 0.0;
    vel += acc * uDt;
    vel *= exp(-uDrag * uDt);
    pos += vel * uDt;
    if (uCollision == 1 && (pos.y - uGround.x) * uGround.w < 0.0) {
      pos.y = uGround.x;
      if (vel.y * uGround.w < 0.0) vel.y = -vel.y * uGround.y;
      vel.x *= 1.0 - uGround.z;
      vel.z *= 1.0 - uGround.z;
    }
    if (uCollision == 2 && uDepthValid == 1) {
      // bounce off what the camera saw last frame: is the particle just behind the drawn surface?
      vec4 clip = uViewProjection * vec4(pos, 1.0);
      if (clip.w > 0.01) {
        vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
        if (uv.x > 0.002 && uv.x < 0.998 && uv.y > 0.002 && uv.y < 0.998) {
          vec3 surface = sceneAt(uv);
          float mine = distance(pos, uCameraPos), wall = distance(surface, uCameraPos);
          if (mine > wall && mine < wall + 0.6) {
            vec2 texel = 1.0 / vec2(textureSize(uDepth, 0));
            vec3 n = normalize(cross(sceneAt(uv + vec2(texel.x, 0.0)) - surface, sceneAt(uv + vec2(0.0, texel.y)) - surface));
            if (dot(n, uCameraPos - surface) < 0.0) n = -n;
            float into = dot(vel, n);
            if (into < 0.0) {
              vec3 along = vel - n * into;
              vel = along * (1.0 - uGround.z) - n * into * uGround.y;
            }
            pos = surface + n * 0.02;
          }
        }
      }
    }
    age += uDt;
    rotation += spin * uDt;
  }
  oPosAge = vec4(pos, age);
  oVelLife = vec4(vel, life);
  oMisc = vec4(seed, size, rotation, spin);
  gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
}
)";

constexpr const char* kSimFragment = R"(#version 330 core
out vec4 oColor;
void main() { oColor = vec4(0.0); }
)";

constexpr const char* kDrawVertex = R"(#version 330 core
layout(location = 0) in vec4 aPosAge;
layout(location = 1) in vec4 aVelLife;
layout(location = 2) in vec4 aMisc;
uniform mat4 uViewProjection;
uniform mat4 uTransform;
uniform vec3 uCameraRight, uCameraUp, uCameraPos;
uniform vec4 uColor[8];
uniform float uSizeCurve[8];
uniform float uStretch;
uniform int uCanvas;
uniform mat3 uCanvasToFramebuffer;
uniform vec2 uFramebufferSize;
out vec2 vUV;
out vec4 vColor;
out float vSeed;
void main() {
  float age = aPosAge.w, life = aVelLife.w;
  if (life <= 0.0 || age >= life) {  // dead: nothing to draw
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vUV = vec2(0.0);
    vColor = vec4(0.0);
    vSeed = 0.0;
    return;
  }
  float t = clamp(age / life, 0.0, 1.0) * 7.0;
  int i0 = int(floor(t));
  int i1 = min(i0 + 1, 7);
  float k = t - float(i0);
  vColor = mix(uColor[i0], uColor[i1], k);
  float size = aMisc.y * mix(uSizeCurve[i0], uSizeCurve[i1], k);
  vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1)) * 2.0 - 1.0;
  vUV = corner;
  vSeed = aMisc.x;
  vec3 center = (uTransform * vec4(aPosAge.xyz, 1.0)).xyz;
  float c = cos(aMisc.z), s = sin(aMisc.z);
  vec2 turned = vec2(corner.x * c - corner.y * s, corner.x * s + corner.y * c);
  if (uCanvas == 1) {
    // 2D: canvas units -> framebuffer pixels -> the screen
    vec2 canvasPos = center.xy + turned * size * 0.5;
    if (uStretch > 0.0) {
      vec2 v = (uTransform * vec4(aVelLife.xyz, 0.0)).xy;
      float speed = length(v);
      if (speed > 1e-4) {
        vec2 dir = v / speed, side = vec2(-dir.y, dir.x);
        canvasPos = center.xy + (side * corner.x + dir * corner.y * (1.0 + speed * uStretch / max(size, 1e-4))) * size * 0.5;
      }
    }
    vec3 px = uCanvasToFramebuffer * vec3(canvasPos, 1.0);
    vec2 ndc = px.xy / uFramebufferSize * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    return;
  }
  vec3 right = uCameraRight, up = uCameraUp;
  vec2 quad = turned;
  if (uStretch > 0.0) {
    // long along the way it flies (sparks, rain), thin across
    vec3 v = mat3(uTransform) * aVelLife.xyz;
    float speed = length(v);
    if (speed > 1e-4) {
      vec3 dir = v / speed;
      vec3 side = cross(dir, normalize(uCameraPos - center));
      float len = length(side);
      if (len > 1e-4) {
        right = side / len;
        up = dir * (1.0 + speed * uStretch / max(size, 1e-4));
        quad = corner;
      }
    }
  }
  vec3 world = center + (right * quad.x + up * quad.y) * size * 0.5;
  gl_Position = uViewProjection * vec4(world, 1.0);
}
)";

constexpr const char* kDrawFragment = R"(#version 330 core
in vec2 vUV;
in vec4 vColor;
in float vSeed;
uniform int uSprite;   // 0 glow, 1 disc, 2 spark, 3 smoke, 4 star, 5 ring, 6 square, 7 texture
uniform sampler2D uTexture;
uniform float uEmissive;
out vec4 oColor;

float hash2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise2(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash2(i), hash2(i + vec2(1, 0)), f.x), mix(hash2(i + vec2(0, 1)), hash2(i + vec2(1, 1)), f.x), f.y);
}

void main() {
  float r = length(vUV);
  float a = 1.0;
  vec3 rgb = vColor.rgb;
  if (uSprite == 0) {            // a soft glowing dot
    a = max(0.0, 1.0 - r);
    a = a * a;
  } else if (uSprite == 1) {     // a disc with a soft edge
    a = 1.0 - smoothstep(0.8, 1.0, r);
  } else if (uSprite == 2) {     // a streak, bright in the middle
    float across = max(0.0, 1.0 - abs(vUV.x));
    float along = max(0.0, 1.0 - abs(vUV.y));
    a = across * across * sqrt(along);
  } else if (uSprite == 3) {     // a puff of smoke: a soft disc with clumps, each particle different
    float n = noise2(vUV * 1.7 + vSeed * 37.0) * 0.6 + noise2(vUV * 3.9 + vSeed * 91.0) * 0.4;
    a = (1.0 - smoothstep(0.25, 1.0, r)) * (0.35 + 0.65 * n);
  } else if (uSprite == 4) {     // a four-pointed star
    float arms = max(0.0, 1.0 - abs(vUV.x) * 7.0) * max(0.0, 1.0 - abs(vUV.y)) +
                 max(0.0, 1.0 - abs(vUV.y) * 7.0) * max(0.0, 1.0 - abs(vUV.x));
    float core = max(0.0, 1.0 - r * 2.5);
    a = clamp(arms + core * core, 0.0, 1.0);
  } else if (uSprite == 5) {     // a ring
    a = 1.0 - smoothstep(0.0, 0.14, abs(r - 0.78));
  } else if (uSprite == 6) {     // a square
    a = 1.0;
  } else {                       // a picture
    vec4 t = texture(uTexture, vUV * vec2(0.5, -0.5) + 0.5);
    rgb *= t.rgb;
    a = t.a;
  }
  a *= vColor.a;
  if (a < 0.004) discard;
  oColor = vec4(rgb * uEmissive, a);
}
)";

GLuint compile(GLenum type, const char* source) {
  const GLuint shader = CreateShader(type);
  ShaderSource(shader, 1, &source, nullptr);
  CompileShader(shader);
  GLint ok = 0;
  GetShaderiv(shader, kCompileStatus, &ok);
  if (!ok) {
    char log[2048] = {};
    GetShaderInfoLog(shader, sizeof(log), nullptr, log);
    std::fprintf(stderr, "[Render] particle shader compile error:\n%s\n", log);
    DeleteShader(shader);
    return 0;
  }
  return shader;
}

// feedback: the outputs the simulation shader writes back into a buffer (set before linking)
GLuint link(const char* vertex, const char* fragment, bool feedback) {
  const GLuint vs = compile(kVertexShader, vertex);
  const GLuint fs = compile(kFragmentShader, fragment);
  if (!vs || !fs) return 0;
  const GLuint program = CreateProgram();
  AttachShader(program, vs);
  AttachShader(program, fs);
  if (feedback) {
    const char* outputs[] = {"oPosAge", "oVelLife", "oMisc"};
    TransformFeedbackVaryings(program, 3, outputs, kInterleavedAttribs);
  }
  LinkProgram(program);
  DeleteShader(vs);
  DeleteShader(fs);
  GLint ok = 0;
  GetProgramiv(program, kLinkStatus, &ok);
  if (!ok) {
    char log[2048] = {};
    GetProgramInfoLog(program, sizeof(log), nullptr, log);
    std::fprintf(stderr, "[Render] particle shader link error:\n%s\n", log);
    DeleteProgram(program);
    return 0;
  }
  return program;
}

void describeLayout(GLuint vbo, GLuint divisor) {
  BindBuffer(kArrayBuffer, vbo);
  for (GLuint i = 0; i < 3; ++i) {
    EnableVertexAttribArray(i);
    VertexAttribPointer(i, 4, kFloat, kFalse, kStride, reinterpret_cast<const void*>(static_cast<std::size_t>(i) * 4 * sizeof(float)));
    VertexAttribDivisor(i, divisor);
  }
}

}  // namespace

bool GLParticles::init() {
  simProgram_ = link(kSimVertex, kSimFragment, true);
  drawProgram_ = link(kDrawVertex, kDrawFragment, false);
  if (!ready()) {
    shutdown();
    return false;
  }
  UseProgram(simProgram_);
  Uniform1i(sim("uDepth"), 0);
  UseProgram(drawProgram_);
  Uniform1i(drw("uTexture"), 0);
  return true;
}

void GLParticles::shutdown() {
  for (Buffer& b : buffers_) release(b);
  buffers_.clear();
  if (simProgram_) DeleteProgram(simProgram_);
  if (drawProgram_) DeleteProgram(drawProgram_);
  simProgram_ = drawProgram_ = 0;
}

GLint GLParticles::sim(const char* name) const { return GetUniformLocation(simProgram_, name); }
GLint GLParticles::drw(const char* name) const { return GetUniformLocation(drawProgram_, name); }

GLParticles::Buffer* GLParticles::find(ParticleBufferHandle handle) {
  if (!handle.valid() || handle.id > buffers_.size() || !buffers_[handle.id - 1].used) return nullptr;
  return &buffers_[handle.id - 1];
}
const GLParticles::Buffer* GLParticles::find(ParticleBufferHandle handle) const {
  if (!handle.valid() || handle.id > buffers_.size() || !buffers_[handle.id - 1].used) return nullptr;
  return &buffers_[handle.id - 1];
}

void GLParticles::release(Buffer& b) {
  if (!b.used) return;
  DeleteBuffers(2, b.vbo);
  DeleteVertexArrays(2, b.simVao);
  DeleteVertexArrays(2, b.drawVao);
  b = Buffer{};
}

ParticleBufferHandle GLParticles::create(std::uint32_t capacity) {
  if (!ready() || capacity == 0) return {};
  Buffer b;
  b.capacity = capacity;
  b.used = true;
  const std::vector<float> zeros(static_cast<std::size_t>(capacity) * kFloatsPerParticle, 0.0f);  // life 0: nobody born yet
  GenBuffers(2, b.vbo);
  GenVertexArrays(2, b.simVao);
  GenVertexArrays(2, b.drawVao);
  for (int i = 0; i < 2; ++i) {
    BindBuffer(kArrayBuffer, b.vbo[i]);
    BufferData(kArrayBuffer, static_cast<GLsizeiptr>(zeros.size() * sizeof(float)), zeros.data(), kDynamicCopy);
    BindVertexArray(b.simVao[i]);
    describeLayout(b.vbo[i], 0);
    BindVertexArray(b.drawVao[i]);
    describeLayout(b.vbo[i], 1);  // one particle per drawn quad
  }
  BindVertexArray(0);
  BindBuffer(kArrayBuffer, 0);
  // reuse a free slot
  for (std::size_t i = 0; i < buffers_.size(); ++i) {
    if (!buffers_[i].used) {
      buffers_[i] = b;
      return ParticleBufferHandle{static_cast<std::uint32_t>(i + 1)};
    }
  }
  buffers_.push_back(b);
  return ParticleBufferHandle{static_cast<std::uint32_t>(buffers_.size())};
}

void GLParticles::destroy(ParticleBufferHandle handle) {
  if (Buffer* b = find(handle)) release(*b);
}

void GLParticles::reset(ParticleBufferHandle handle) {
  Buffer* b = find(handle);
  if (!b) return;
  const std::vector<float> zeros(static_cast<std::size_t>(b->capacity) * kFloatsPerParticle, 0.0f);
  for (int i = 0; i < 2; ++i) {
    BindBuffer(kArrayBuffer, b->vbo[i]);
    BufferData(kArrayBuffer, static_cast<GLsizeiptr>(zeros.size() * sizeof(float)), zeros.data(), kDynamicCopy);
  }
  BindBuffer(kArrayBuffer, 0);
}

std::uint32_t GLParticles::capacity(ParticleBufferHandle handle) const {
  const Buffer* b = find(handle);
  return b ? b->capacity : 0;
}

void GLParticles::simulate(ParticleBufferHandle handle, const ParticleSimParams& p, const SceneView& scene) {
  Buffer* b = find(handle);
  if (!b || !ready()) return;
  UseProgram(simProgram_);
  Uniform1f(sim("uDt"), p.dt);
  Uniform1f(sim("uTime"), p.time);
  Uniform1i(sim("uSeed"), static_cast<GLint>(p.seed));
  Uniform1i(sim("uSpawnFirst"), static_cast<GLint>(p.spawnFirst));
  Uniform1i(sim("uSpawnCount"), static_cast<GLint>(p.spawnCount));
  Uniform1i(sim("uCapacity"), static_cast<GLint>(b->capacity));
  UniformMatrix4fv(sim("uEmitter"), 1, kFalse, glm::value_ptr(p.emitter));
  Uniform1i(sim("uPlanar"), p.planar ? 1 : 0);
  Uniform1i(sim("uShape"), static_cast<GLint>(p.shape));
  Uniform3fv(sim("uShapeSize"), 1, glm::value_ptr(p.shapeSize));
  Uniform1f(sim("uRingInner"), p.ringInner);
  Uniform3fv(sim("uDirection"), 1, glm::value_ptr(p.direction));
  Uniform1f(sim("uSpread"), p.spread);
  Uniform2fv(sim("uSpeed"), 1, glm::value_ptr(p.speed));
  Uniform1f(sim("uRadialSpeed"), p.radialSpeed);
  Uniform2fv(sim("uLife"), 1, glm::value_ptr(p.life));
  Uniform2fv(sim("uSize"), 1, glm::value_ptr(p.size));
  Uniform1f(sim("uRandomRotation"), p.randomRotation);
  Uniform2fv(sim("uSpin"), 1, glm::value_ptr(p.spin));
  Uniform3fv(sim("uAcceleration"), 1, glm::value_ptr(p.acceleration));
  Uniform1f(sim("uDrag"), p.drag);
  Uniform3f(sim("uNoise"), p.noiseStrength, p.noiseFrequency, p.noiseSpeed);
  Uniform3fv(sim("uCenter"), 1, glm::value_ptr(p.center));
  const glm::vec4 vortex{p.vortexAxis, p.vortex};
  Uniform4fv(sim("uVortex"), 1, glm::value_ptr(vortex));
  Uniform1f(sim("uAttraction"), p.attraction);
  Uniform1i(sim("uCollision"), static_cast<GLint>(p.collision));
  const glm::vec4 ground{p.groundHeight, p.bounce, p.friction, p.up};
  Uniform4fv(sim("uGround"), 1, glm::value_ptr(ground));
  Uniform1i(sim("uDepthValid"), scene.depthTexture != 0 ? 1 : 0);
  UniformMatrix4fv(sim("uViewProjection"), 1, kFalse, glm::value_ptr(scene.viewProjection));
  UniformMatrix4fv(sim("uInvViewProjection"), 1, kFalse, glm::value_ptr(scene.invViewProjection));
  Uniform3fv(sim("uCameraPos"), 1, glm::value_ptr(scene.cameraPosition));
  ActiveTexture(kTexture0);
  BindTexture(kTexture2D, scene.depthTexture);

  const int from = b->current, to = 1 - b->current;
  Enable(kRasterizerDiscard);  // nothing is drawn: only the outputs are kept
  BindVertexArray(b->simVao[from]);
  BindBufferBase(kTransformFeedbackBuffer, 0, b->vbo[to]);
  BeginTransformFeedback(kPoints);
  DrawArrays(kPoints, 0, static_cast<GLsizei>(b->capacity));
  EndTransformFeedback();
  BindBufferBase(kTransformFeedbackBuffer, 0, 0);
  Disable(kRasterizerDiscard);
  BindVertexArray(0);
  BindTexture(kTexture2D, 0);
  b->current = to;
}

void GLParticles::draw(ParticleBufferHandle handle, const ParticleDrawParams& p, const DrawView& view) {
  Buffer* b = find(handle);
  if (!b || !ready()) return;
  UseProgram(drawProgram_);
  UniformMatrix4fv(drw("uViewProjection"), 1, kFalse, glm::value_ptr(view.viewProjection));
  UniformMatrix4fv(drw("uTransform"), 1, kFalse, glm::value_ptr(p.transform));
  Uniform3fv(drw("uCameraRight"), 1, glm::value_ptr(view.cameraRight));
  Uniform3fv(drw("uCameraUp"), 1, glm::value_ptr(view.cameraUp));
  Uniform3fv(drw("uCameraPos"), 1, glm::value_ptr(view.cameraPosition));
  Uniform4fv(drw("uColor"), 8, glm::value_ptr(p.colorOverLife[0]));
  Uniform1fv(drw("uSizeCurve"), 8, p.sizeOverLife.data());
  Uniform1f(drw("uStretch"), p.stretch);
  Uniform1i(drw("uCanvas"), p.canvas ? 1 : 0);
  UniformMatrix3fv(drw("uCanvasToFramebuffer"), 1, kFalse, glm::value_ptr(p.canvasToFramebuffer));
  Uniform2fv(drw("uFramebufferSize"), 1, glm::value_ptr(view.framebufferSize));
  Uniform1i(drw("uSprite"), static_cast<GLint>(p.sprite));
  Uniform1f(drw("uEmissive"), p.emissive);
  ActiveTexture(kTexture0);
  BindTexture(kTexture2D, view.texture);
  Enable(kBlend);
  BlendFunc(kSrcAlpha, p.blend == ParticleBlend::Additive ? kOne : kOneMinusSrcAlpha);
  BindVertexArray(b->drawVao[b->current]);
  DrawArraysInstanced(kTriangleStrip, 0, 4, static_cast<GLsizei>(b->capacity));
  BindVertexArray(0);
}

std::vector<ParticleState> GLParticles::read(ParticleBufferHandle handle) {
  std::vector<ParticleState> out;
  Buffer* b = find(handle);
  if (!b) return out;
  std::vector<float> raw(static_cast<std::size_t>(b->capacity) * kFloatsPerParticle);
  BindBuffer(kArrayBuffer, b->vbo[b->current]);
  GetBufferSubData(kArrayBuffer, 0, static_cast<GLsizeiptr>(raw.size() * sizeof(float)), raw.data());
  BindBuffer(kArrayBuffer, 0);
  out.resize(b->capacity);
  for (std::size_t i = 0; i < out.size(); ++i) {
    const float* f = raw.data() + i * kFloatsPerParticle;
    out[i].position = {f[0], f[1], f[2]};
    out[i].age = f[3];
    out[i].velocity = {f[4], f[5], f[6]};
    out[i].life = f[7];
    out[i].seed = f[8];
    out[i].size = f[9];
    out[i].rotation = f[10];
    out[i].spin = f[11];
  }
  return out;
}

}  // namespace devibe::render
