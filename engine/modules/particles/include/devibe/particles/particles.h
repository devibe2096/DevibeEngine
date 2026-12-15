#pragma once
// Module "particles": effects made of many small sprites, simulated on the graphics card, after
// Unreal's Niagara.
//
//   ParticleSystem3D / ParticleSystem2D        the effect: plays, loops, holds emitters (a Niagara System)
//     ParticleEmitter3D / ParticleEmitter2D    child nodes. Each is a stack of "modules", shown as
//                                              groups of properties in the inspector:
//        Emitter Update    how many are born: per second, in bursts
//        Particle Spawn    where and how they start: shape, direction, speed, lifetime, size
//        Particle Update   what moves them: gravity, drag, turbulence, vortex, attraction, collision
//        Render            what they look like: sprite, blending, color and size over their life
//
// A template fills an emitter with ready-made values (fountain, fire, smoke, sparks, rain, snow,
// magic, explosion, fireflies); createEffect() makes a whole system from one.
//
// The particles are moved by the GPU (render::Renderer::simulateParticles). This module keeps the
// books (how many are born in this step, into which slots) and turns node properties into the
// renderer's numbers. Turn it off with -DDEVIBE_MODULE_PARTICLES=OFF.

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/nodes/node.h"
#include "devibe/render/renderer.h"

namespace devibe::particles {

void registerModule();  // safe to call more than once

bool isSystem(const nodes::Node& n);
bool isEmitter(const nodes::Node& n);
bool is2D(const nodes::Node& n);  // a 2D system or emitter (canvas units, y down)

// ---- templates
enum class Template : int { None, Fountain, Fire, Smoke, Sparks, Rain, Snow, Magic, Explosion, Fireflies, Count };
const char* templateName(Template t);     // "Fountain" (used as an id)
const char* templateLabelJa(Template t);  // "噴水"
Template templateFromName(const std::string& name);  // None when unknown
// Sets an emitter's properties to the template's values (a 2D emitter gets pixel sizes).
void applyTemplate(nodes::Node& emitter, Template t);
// A whole effect under `parent`: a system with one or more emitters (fire = flames, smoke and sparks).
nodes::Node* createEffect(nodes::SceneTree& tree, nodes::Node* parent, Template t, bool make2D);

// ---- one emitter's bookkeeping
struct EmitterState {
  std::uint32_t capacity = 0;
  std::uint32_t cursor = 0;    // the next slot to give out (slots go round in a ring)
  float spawnDebt = 0.0f;      // parts of particles not born yet
  float time = 0.0f;           // seconds since the emitter started
  float burstTimer = 0.0f;     // seconds until the next burst
  bool burstDone = false;      // the first burst happened
  std::uint32_t step = 0;      // counts steps (the random seed of each)
};
struct SpawnPlan {
  std::uint32_t first = 0, count = 0;
};
// How many particles the emitter may hold: its "max_particles", or (0 = automatic) enough for its
// rate, lifetime and bursts.
std::uint32_t capacityOf(const nodes::Node& emitter);
// Moves the emitter's clock on by dt and says which slots are born now.
SpawnPlan advanceEmitter(EmitterState& state, const nodes::Node& emitter, float dt, bool emitting);
// The renderer's numbers, from the emitter's properties and its place in the scene.
render::ParticleSimParams simParams(const nodes::Node& emitter, const EmitterState& state, const SpawnPlan& plan, float dt);
render::ParticleDrawParams drawParams(const nodes::Node& emitter);
// The longest a particle of the emitter lives (seconds).
float maxLifetime(const nodes::Node& emitter);

// ---- all particle systems of a scene, running on a renderer
class ParticleSystems {
 public:
  explicit ParticleSystems(render::Renderer& renderer);
  ~ParticleSystems();
  ParticleSystems(const ParticleSystems&) = delete;
  ParticleSystems& operator=(const ParticleSystems&) = delete;

  void setProjectDir(std::string utf8Dir) { projectDir_ = std::move(utf8Dir); }  // where sprite pictures are
  // Play begins: everything starts fresh (systems with autoplay run, the others wait for restart()).
  void start();
  // Forgets everything (leaving play, another scene): the next update starts fresh.
  void clear();
  // One step of every emitter. preview: the editor, where every system runs and a one-shot effect
  // repeats so it can be looked at.
  void update(const nodes::SceneTree& tree, float dt, bool preview);
  // Sends this frame's particles to the renderer: the 3D ones, or the 2D ones (drawn on the canvas).
  // front: the 2D emitters with "draw_in_front" on (call after the 2D nodes) or off (call before them).
  void draw3D(const nodes::SceneTree& tree);
  void draw2D(const nodes::SceneTree& tree, const glm::mat3& canvasToFramebuffer, bool front);
  // Starts a system again from the beginning (the console, a sequence). False: not a system.
  bool restart(const nodes::SceneTree& tree, nodes::NodeId system);
  void setPlaying(nodes::NodeId system, bool playing);

  // For tests and counters. Reads the GPU buffer back, so it is slow.
  std::vector<render::ParticleState> readback(nodes::NodeId emitter);
  int aliveCount(nodes::NodeId emitter);
  int emitterCount() const { return static_cast<int>(emitters_.size()); }

 private:
  struct Emitter {
    render::ParticleBufferHandle buffer;
    EmitterState state;
    nodes::NodeId system = nodes::kNoNode;
  };
  struct System {
    float time = 0.0f;
    bool playing = true;
    bool fresh = true;  // just made or restarted: prewarm on the next update
  };
  void step(const nodes::Node& system, const nodes::Node& emitter, Emitter& e, float dt, bool emitting);
  std::uint32_t texture(const std::string& path);

  render::Renderer& renderer_;
  std::string projectDir_;
  bool playMode_ = false;
  std::unordered_map<nodes::NodeId, Emitter> emitters_;
  std::unordered_map<nodes::NodeId, System> systems_;
  std::unordered_map<std::string, std::uint32_t> textures_;
};

// Runs the same emitter on the GPU and on the CPU reference (render::simulateParticlesCpu) and
// compares the particles. Empty text: they match. Otherwise what differs (for the log and tests).
std::string selfCheck(render::Renderer& renderer);

}  // namespace devibe::particles
