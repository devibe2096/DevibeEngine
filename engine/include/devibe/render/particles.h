#pragma once
// GPU particles, the part the renderer knows: a buffer of particles that lives on the graphics
// card, one simulation step for it (every particle is moved by the GPU), and drawing it.
//
// What an emitter does is described as plain numbers (ParticleSimParams / ParticleDrawParams): the
// "modules" of the emitter (spawn shape, forces, color over life ...) are filled in by the particles
// module from node properties. The same step also exists on the CPU (simulateParticlesCpu): tests
// use it to check the GPU, and it tells what the numbers mean.

#include <array>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace devibe::render {

struct ParticleBufferHandle {
  std::uint32_t id = 0;
  bool valid() const { return id != 0; }
};

// One particle as the GPU keeps it (3 x 4 numbers).
struct ParticleState {
  glm::vec3 position{0.0f};
  float age = 0.0f;       // seconds since it was born
  glm::vec3 velocity{0.0f};
  float life = 0.0f;      // seconds it lives; 0 = never born. Alive while age < life
  float seed = 0.0f;      // 0..1, its own random number (used when drawing)
  float size = 0.0f;      // meters (2D: canvas units)
  float rotation = 0.0f;  // radians
  float spin = 0.0f;      // radians per second
  bool alive() const { return life > 0.0f && age < life; }
};

enum class ParticleShape : int { Point, Sphere, Box, Ring, Line };
enum class ParticleCollision : int { None, Ground, SceneDepth };
enum class ParticleBlend : int { Additive, Alpha };
enum class ParticleSprite : int { Glow, Disc, Spark, Smoke, Star, Ring, Square, Texture };

// One simulation step of one emitter.
struct ParticleSimParams {
  float dt = 0.0f;
  float time = 0.0f;       // seconds since the emitter started (noise scrolls with it)
  std::uint32_t seed = 1;  // changes every step, so new particles differ
  // The slots [spawnFirst, spawnFirst + spawnCount) are born in this step (wrapping at `capacity`).
  // Slots are given out in a ring, so the one taken is the oldest.
  std::uint32_t spawnFirst = 0, spawnCount = 0, capacity = 0;
  glm::mat4 emitter{1.0f};  // emitter space -> simulation space (identity when the particles stay in emitter space)
  bool planar = false;      // 2D: shapes and directions stay in the XY plane (a "sphere" is a disc, a ring lies flat)

  // ---- particle spawn
  ParticleShape shape = ParticleShape::Point;
  glm::vec3 shapeSize{0.5f};   // sphere: x = radius. box: half extents. ring: x = radius. line: x = half length
  float ringInner = 0.0f;      // ring: 0 = a full disc, 1 = only the rim
  glm::vec3 direction{0.0f, 1.0f, 0.0f};  // in emitter space
  float spread = 0.0f;         // radians: the cone around `direction`
  glm::vec2 speed{1.0f};       // min, max
  float radialSpeed = 0.0f;    // extra speed away from the shape's middle
  glm::vec2 life{1.0f};        // min, max seconds
  glm::vec2 size{0.1f};        // min, max
  float randomRotation = 0.0f; // radians: start rotation is random within +- this
  glm::vec2 spin{0.0f};        // min, max radians per second

  // ---- particle update
  glm::vec3 acceleration{0.0f};   // gravity and wind
  float drag = 0.0f;              // how fast the speed dies away (per second)
  float noiseStrength = 0.0f;     // swirling turbulence (curl noise): acceleration
  float noiseFrequency = 1.0f;    // swirls per meter
  float noiseSpeed = 0.5f;        // how fast the swirls change
  glm::vec3 center{0.0f};         // the emitter's place in simulation space (vortex and attraction turn around it)
  glm::vec3 vortexAxis{0.0f, 1.0f, 0.0f};
  float vortex = 0.0f;            // turning around the axis: acceleration per meter from it
  float attraction = 0.0f;        // toward the center (negative: away)
  ParticleCollision collision = ParticleCollision::None;
  float groundHeight = 0.0f;
  float up = 1.0f;                // +1: y points up (3D). -1: y points down (the 2D canvas): the ground is below
  float bounce = 0.3f;            // 0 = stops, 1 = keeps all its speed
  float friction = 0.2f;          // sideways speed lost at each bounce (0..1)
  // SceneDepth: particles bounce off what the camera saw in the last frame
  glm::mat4 viewProjection{1.0f};
};

// How one emitter's particles are drawn.
struct ParticleDrawParams {
  glm::mat4 transform{1.0f};  // simulation space -> world (the emitter's transform when particles stay in emitter space)
  ParticleBlend blend = ParticleBlend::Additive;
  ParticleSprite sprite = ParticleSprite::Glow;
  std::uint32_t texture = 0;  // TextureHandle id (ParticleSprite::Texture)
  // over the particle's life (t = age / life): 8 evenly spaced samples
  std::array<glm::vec4, 8> colorOverLife{};
  std::array<float, 8> sizeOverLife{};
  float emissive = 1.0f;  // brightness: above 1 glows when bloom is on
  float stretch = 0.0f;   // sprites grow along their velocity (seconds of travel), e.g. sparks and rain
  // 2D: positions are canvas units and the particles are drawn on top like the 2D nodes
  bool canvas = false;
  glm::mat3 canvasToFramebuffer{1.0f};
};

// The same step as the GPU's, for tests and as a reference. `particles` has `capacity` slots.
void simulateParticlesCpu(std::vector<ParticleState>& particles, const ParticleSimParams& params);

}  // namespace devibe::render
