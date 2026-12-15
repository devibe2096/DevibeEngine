// One step of a particle emitter on the CPU. It does exactly what the GPU's step does (the shader in
// render/gl/particles_gl.cpp, kept line for line the same), so tests can check the GPU against it
// and so the numbers in ParticleSimParams have one written-down meaning.

#include <cmath>

#include "devibe/render/particles.h"

namespace devibe::render {
namespace {

constexpr float kTwoPi = 6.28318530718f;

std::uint32_t hashU(std::uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

// 0..1 from 24 bits, so the CPU and the GPU get exactly the same number.
float rnd(std::uint32_t& state) {
  state = hashU(state);
  return static_cast<float>(state >> 8) * (1.0f / 16777216.0f);
}

float mix(float a, float b, float t) { return a + (b - a) * t; }

glm::vec3 curl1(glm::vec3 p, float t) {
  return {-1.1f * std::sin(p.y * 1.1f + 3.3f) - std::cos(p.z + t * 1.1f + 2.1f),
          -1.3f * std::sin(p.z * 1.3f + 1.7f) - std::cos(p.x + t * 0.9f + 4.2f),
          -1.2f * std::sin(p.x * 1.2f + 0.4f) - std::cos(p.y + t)};
}

// A swirling field with no sources or sinks (the curl of a wavy potential): particles follow it
// like smoke follows air.
glm::vec3 curl(glm::vec3 p, float t) { return curl1(p, t) + 0.5f * curl1(p * 2.03f + glm::vec3{11.7f}, t * 1.7f); }

}  // namespace

void simulateParticlesCpu(std::vector<ParticleState>& particles, const ParticleSimParams& s) {
  const std::uint32_t capacity = static_cast<std::uint32_t>(particles.size());
  for (std::uint32_t id = 0; id < capacity; ++id) {
    ParticleState& p = particles[id];
    std::uint32_t rel = id >= s.spawnFirst ? id - s.spawnFirst : id + capacity - s.spawnFirst;
    if (rel < s.spawnCount) {
      // ---- born in this step
      std::uint32_t state = hashU(id * 747796405U + s.seed * 2891336453U + 1U);
      const float u1 = rnd(state), u2 = rnd(state), u3 = rnd(state);
      glm::vec3 local{0.0f}, outward{0.0f};
      if (s.planar) {
        // 2D: everything in the XY plane
        const float a = kTwoPi * u1;
        switch (s.shape) {
          case ParticleShape::Point: break;
          case ParticleShape::Sphere:  // a disc
            outward = {std::cos(a), std::sin(a), 0.0f};
            local = outward * (std::sqrt(u2) * s.shapeSize.x);
            break;
          case ParticleShape::Box:
            local = {(2.0f * u1 - 1.0f) * s.shapeSize.x, (2.0f * u2 - 1.0f) * s.shapeSize.y, 0.0f};
            if (glm::length(local) > 1e-6f) outward = local / glm::length(local);
            break;
          case ParticleShape::Ring:
            outward = {std::cos(a), std::sin(a), 0.0f};
            local = outward * (mix(s.ringInner, 1.0f, std::sqrt(u2)) * s.shapeSize.x);
            break;
          case ParticleShape::Line:
            local = {(2.0f * u1 - 1.0f) * s.shapeSize.x, 0.0f, 0.0f};
            break;
        }
      } else {
        switch (s.shape) {
          case ParticleShape::Point: break;
          case ParticleShape::Sphere: {
            const float z = 1.0f - 2.0f * u1;
            const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
            const float a = kTwoPi * u2;
            outward = {r * std::cos(a), z, r * std::sin(a)};
            local = outward * (std::pow(u3, 1.0f / 3.0f) * s.shapeSize.x);
            break;
          }
          case ParticleShape::Box: {
            local = (glm::vec3{u1, u2, u3} * 2.0f - 1.0f) * s.shapeSize;
            const float len = glm::length(local);
            if (len > 1e-6f) outward = local / len;
            break;
          }
          case ParticleShape::Ring: {
            const float a = kTwoPi * u1;
            outward = {std::cos(a), 0.0f, std::sin(a)};
            local = outward * (mix(s.ringInner, 1.0f, std::sqrt(u2)) * s.shapeSize.x);
            break;
          }
          case ParticleShape::Line:
            local = {(2.0f * u1 - 1.0f) * s.shapeSize.x, 0.0f, 0.0f};
            break;
        }
      }
      const float u4 = rnd(state), u5 = rnd(state);
      glm::vec3 dir = glm::dot(s.direction, s.direction) > 1e-12f ? glm::normalize(s.direction) : glm::vec3{0.0f, 1.0f, 0.0f};
      if (s.planar) {
        // turned inside the plane by up to +-spread
        const float turn = (2.0f * u4 - 1.0f) * s.spread;
        const float c = std::cos(turn), si = std::sin(turn);
        dir = {dir.x * c - dir.y * si, dir.x * si + dir.y * c, 0.0f};
      } else if (s.spread > 0.0f) {
        const float cosT = mix(1.0f, std::cos(s.spread), u4);
        const float sinT = std::sqrt(std::max(0.0f, 1.0f - cosT * cosT));
        const float phi = kTwoPi * u5;
        const glm::vec3 up = std::abs(dir.y) < 0.99f ? glm::vec3{0.0f, 1.0f, 0.0f} : glm::vec3{1.0f, 0.0f, 0.0f};
        const glm::vec3 t1 = glm::normalize(glm::cross(up, dir));
        const glm::vec3 t2 = glm::cross(dir, t1);
        dir = dir * cosT + (t1 * std::cos(phi) + t2 * std::sin(phi)) * sinT;
      }
      const float u6 = rnd(state);
      const glm::vec3 v = dir * mix(s.speed.x, s.speed.y, u6) + outward * s.radialSpeed;
      p.position = glm::vec3(s.emitter * glm::vec4(local, 1.0f));
      p.velocity = glm::mat3(s.emitter) * v;
      const float u7 = rnd(state);
      p.life = mix(s.life.x, s.life.y, u7);
      p.seed = rnd(state);
      const float u9 = rnd(state);
      p.size = mix(s.size.x, s.size.y, u9);
      const float u10 = rnd(state);
      p.rotation = (u10 * 2.0f - 1.0f) * s.randomRotation;
      const float u11 = rnd(state);
      p.spin = mix(s.spin.x, s.spin.y, u11);
      // births are spread inside the step, so fast emitters do not come out in clumps
      const float sub = rnd(state) * s.dt;
      p.position += p.velocity * sub;
      p.age = sub;
    } else if (p.life > 0.0f && p.age < p.life) {
      // ---- alive: forces, then move
      glm::vec3 acc = s.acceleration;
      if (s.noiseStrength != 0.0f) acc += curl(p.position * s.noiseFrequency, s.time * s.noiseSpeed) * s.noiseStrength;
      if (s.vortex != 0.0f) {
        const glm::vec3 axis = glm::dot(s.vortexAxis, s.vortexAxis) > 1e-12f ? glm::normalize(s.vortexAxis) : glm::vec3{0.0f, 1.0f, 0.0f};
        const glm::vec3 r = p.position - s.center;
        const glm::vec3 radial = r - axis * glm::dot(r, axis);
        acc += glm::cross(axis, radial) * s.vortex;
      }
      if (s.attraction != 0.0f) {
        const glm::vec3 to = s.center - p.position;
        const float d = glm::length(to);
        if (d > 1e-4f) acc += to / d * s.attraction;
      }
      if (s.planar) acc.z = 0.0f;  // 2D: nothing pushes out of the plane
      p.velocity += acc * s.dt;
      p.velocity *= std::exp(-s.drag * s.dt);
      p.position += p.velocity * s.dt;
      if (s.collision == ParticleCollision::Ground && (p.position.y - s.groundHeight) * s.up < 0.0f) {
        p.position.y = s.groundHeight;
        if (p.velocity.y * s.up < 0.0f) p.velocity.y = -p.velocity.y * s.bounce;
        p.velocity.x *= 1.0f - s.friction;
        p.velocity.z *= 1.0f - s.friction;
      }
      // (SceneDepth collision needs the picture the GPU drew: only the GPU step does it.)
      p.age += s.dt;
      p.rotation += p.spin * s.dt;
    }
  }
}

}  // namespace devibe::render
