// Module particles, the parts that need no graphics card: the node classes, the templates, an
// emitter's bookkeeping (how many are born, into which slots), the numbers handed to the renderer,
// and the CPU reference of the simulation step (the GPU step is compared with it by the sandbox
// test "particles check").

#include <cmath>

#include "devibe/nodes/node.h"
#include "devibe/particles/particles.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::particles;

namespace {
bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

nodes::Node* makeEmitter(nodes::SceneTree& tree, bool flat = false) {
  registerModule();
  nodes::Node* system = tree.create(flat ? "ParticleSystem2D" : "ParticleSystem3D", &tree.root(), "Fx");
  return tree.create(flat ? "ParticleEmitter2D" : "ParticleEmitter3D", system, "Emitter");
}

int aliveCount(const std::vector<render::ParticleState>& ps) {
  int n = 0;
  for (const auto& p : ps) n += p.alive() ? 1 : 0;
  return n;
}
}  // namespace

TEST_CASE(classes_and_module_groups) {
  registerModule();
  nodes::ClassDB& db = nodes::ClassDB::instance();
  CHECK(db.isA("ParticleSystem3D", "Node3D") && db.isA("ParticleEmitter3D", "Node3D"));
  CHECK(db.isA("ParticleSystem2D", "Node2D") && db.isA("ParticleEmitter2D", "Node2D"));
  CHECK(db.find("ParticleEmitter3D")->module == "particles");
  // the emitter's modules are groups of properties, like Niagara's stack
  int groups[4] = {0, 0, 0, 0};
  for (const nodes::PropertyInfo* p : db.properties("ParticleEmitter3D")) {
    if (p->group.find("Emitter Update") == 0) ++groups[0];
    if (p->group.find("Particle Spawn") == 0) ++groups[1];
    if (p->group.find("Particle Update") == 0) ++groups[2];
    if (p->group.find("Render") == 0) ++groups[3];
  }
  CHECK(groups[0] >= 5 && groups[1] >= 10 && groups[2] >= 8 && groups[3] >= 8);
  // 2D emitters think in pixels and y down
  nodes::SceneTree tree("Node2D", "Scene");
  nodes::Node* e2 = makeEmitter(tree, true);
  CHECK(e2 && is2D(*e2) && isEmitter(*e2));
  CHECK(e2->getVec3("direction").y < 0.0f && e2->getVec3("gravity").y > 0.0f && e2->getFloat("speed_min") > 50.0f);
}

TEST_CASE(spawn_counts_and_the_ring_of_slots) {
  nodes::SceneTree tree("Node3D", "Scene");
  nodes::Node* e = makeEmitter(tree);
  e->set("spawn_rate", 100.0f);
  e->set("lifetime_min", 1.0f);
  e->set("lifetime_max", 2.0f);
  CHECK(capacityOf(*e) >= 200 && capacityOf(*e) < 400);  // room for everything alive at once
  e->set("max_particles", 64);
  CHECK(capacityOf(*e) == 64);
  EmitterState s;
  s.capacity = 64;
  // 100 a second for one second in 60 steps: 100 born, slot numbers going round the ring
  std::uint32_t total = 0, expectedFirst = 0;
  for (int i = 0; i < 60; ++i) {
    const SpawnPlan plan = advanceEmitter(s, *e, 1.0f / 60.0f, true);
    CHECK(plan.first == expectedFirst);
    total += plan.count;
    expectedFirst = (expectedFirst + plan.count) % 64;
  }
  CHECK(total == 100 || total == 99);  // (the last part of a particle may still be owed)
  CHECK(near(s.time, 1.0f) && s.step == 60);
  // not emitting: the clock runs, nobody is born
  const SpawnPlan idle = advanceEmitter(s, *e, 0.5f, false);
  CHECK(idle.count == 0 && near(s.time, 1.5f));
  // bursts: once at the start, then every interval
  e->set("spawn_rate", 0.0f);
  e->set("burst_count", 10);
  e->set("burst_interval", 0.25f);
  EmitterState b;
  b.capacity = 64;
  std::uint32_t bursts = 0;
  for (int i = 0; i < 60; ++i) bursts += advanceEmitter(b, *e, 1.0f / 60.0f, true).count;
  CHECK(bursts == 40 || bursts == 50);  // at 0, 0.25, 0.5, 0.75 (and 1.0 if the last step reaches it)
  // a burst larger than the buffer is cut to the buffer
  e->set("burst_count", 1000);
  EmitterState big;
  big.capacity = 64;
  CHECK(advanceEmitter(big, *e, 1.0f / 60.0f, true).count == 64);
}

TEST_CASE(numbers_for_the_renderer) {
  nodes::SceneTree tree("Node3D", "Scene");
  nodes::Node* e = makeEmitter(tree);
  e->parent()->set("position", glm::vec3{2, 0, 0});
  e->set("position", glm::vec3{0, 1, 0});
  e->set("spread_degrees", 90.0f);
  e->set("collision", 1);
  e->set("collision_height", 0.25f);
  EmitterState s;
  s.capacity = 128;
  s.time = 3.0f;
  render::ParticleSimParams p = simParams(*e, s, SpawnPlan{5, 7}, 1.0f / 60.0f);
  CHECK(p.spawnFirst == 5 && p.spawnCount == 7 && p.capacity == 128 && near(p.time, 3.0f));
  CHECK(near(p.emitter[3].x, 2.0f) && near(p.emitter[3].y, 1.0f));  // born where the emitter is
  CHECK(near(p.center.x, 2.0f) && near(p.center.y, 1.0f));
  CHECK(near(p.spread, 3.14159265f * 0.5f) && !p.planar && near(p.up, 1.0f));
  CHECK(p.collision == render::ParticleCollision::Ground && near(p.groundHeight, 0.25f));
  // "moves with the emitter": simulated in the emitter's own space, drawn where the emitter is
  e->set("local_space", true);
  p = simParams(*e, s, SpawnPlan{}, 1.0f / 60.0f);
  CHECK(near(p.emitter[3].x, 0.0f) && near(p.center.x, 0.0f));
  CHECK(near(drawParams(*e).transform[3].x, 2.0f));
  // color and size over life: 8 samples from start, middle and end
  e->set("color_start", glm::vec4{1, 0, 0, 1});
  e->set("color_middle", glm::vec4{0, 1, 0, 1});
  e->set("color_end", glm::vec4{0, 0, 1, 0});
  e->set("scale_start", 1.0f);
  e->set("scale_end", 3.0f);
  const render::ParticleDrawParams d = drawParams(*e);
  CHECK(near(d.colorOverLife[0].r, 1.0f) && near(d.colorOverLife[7].b, 1.0f) && near(d.colorOverLife[7].a, 0.0f));
  CHECK(d.colorOverLife[3].g > 0.7f);  // near the middle
  CHECK(near(d.sizeOverLife[0], 1.0f) && near(d.sizeOverLife[7], 3.0f));
  // a 2D emitter: flat, y down, drawn on the canvas
  nodes::SceneTree t2("Node2D", "Scene");
  nodes::Node* e2 = makeEmitter(t2, true);
  e2->parent()->set("position", glm::vec2{300, 200});
  EmitterState s2;
  s2.capacity = 64;
  const render::ParticleSimParams p2 = simParams(*e2, s2, SpawnPlan{}, 1.0f / 60.0f);
  CHECK(p2.planar && near(p2.up, -1.0f) && near(p2.emitter[3].x, 300.0f) && near(p2.emitter[3].y, 200.0f));
  CHECK(drawParams(*e2).canvas);
}

TEST_CASE(templates_and_whole_effects) {
  nodes::SceneTree tree("Node3D", "Scene");
  nodes::Node* e = makeEmitter(tree);
  const float before = e->getFloat("spawn_rate");
  applyTemplate(*e, Template::Smoke);
  CHECK(e->getInt("template") == static_cast<int>(Template::Smoke));
  CHECK(e->getInt("sprite") == 3 && e->getInt("blend") == 1 && e->getFloat("spawn_rate") != before);
  // picking another template starts from the defaults again (smoke's blend does not stay)
  e->set("template", static_cast<int>(Template::Sparks));
  CHECK(e->getInt("blend") == 0 && e->getInt("sprite") == 2 && e->getFloat("stretch") > 0.0f);
  CHECK(templateFromName("fire") == Template::Fire && templateFromName("雨") == Template::Rain);
  CHECK(templateFromName("no such effect") == Template::None);
  // fire is three emitters; an explosion plays once
  nodes::Node* fire = createEffect(tree, &tree.root(), Template::Fire, false);
  CHECK(fire && isSystem(*fire) && fire->childCount() == 3 && fire->getBool("loop"));
  nodes::Node* boom = createEffect(tree, &tree.root(), Template::Explosion, false);
  CHECK(boom && !boom->getBool("loop") && boom->childCount() == 3 && boom->child(0)->getInt("burst_count") > 0);
  // the 2D version: 2D nodes, pixel sizes
  nodes::SceneTree t2("Node2D", "Scene");
  nodes::Node* rain = createEffect(t2, &t2.root(), Template::Rain, true);
  CHECK(rain && rain->type() == "ParticleSystem2D" && rain->child(0)->type() == "ParticleEmitter2D");
  CHECK(rain->child(0)->getVec3("direction").y > 0.0f);          // down the screen
  CHECK(rain->child(0)->getFloat("speed_min") > 300.0f);         // pixels per second
  CHECK(rain->child(0)->getVec2("position").y < 0.0f);           // falls from above the system
}

TEST_CASE(the_cpu_step_gravity_lifetime_and_ground) {
  // one particle a step straight up at 4 m/s, gravity 10: after t seconds y = 4t - 5t^2
  std::vector<render::ParticleState> ps(256);
  render::ParticleSimParams p;
  p.capacity = 256;
  p.direction = {0, 1, 0};
  p.speed = {4.0f, 4.0f};
  p.life = {0.5f, 0.5f};
  p.size = {0.1f, 0.1f};
  p.acceleration = {0, -10, 0};
  const float dt = 1.0f / 120.0f;
  std::uint32_t cursor = 0;
  for (int step = 0; step < 60; ++step) {
    p.dt = dt;
    p.seed = static_cast<std::uint32_t>(step) + 1;
    p.spawnFirst = cursor;
    p.spawnCount = 1;
    cursor = (cursor + 1) % 256;
    render::simulateParticlesCpu(ps, p);
  }
  CHECK(aliveCount(ps) == 60);  // 0.5 s of life at one a step for 0.5 s: all still alive
  int onCurve = 0;
  for (const auto& s : ps) {
    if (!s.alive()) continue;
    const float t = s.age;
    onCurve += std::fabs(s.position.y - (4.0f * t - 5.0f * t * t)) < 0.05f && near(s.position.x, 0.0f) && near(s.life, 0.5f) ? 1 : 0;
  }
  CHECK(onCurve == 60);  // (steps of 1/120 s, so close to the curve but not exactly on it)
  // more steps without births: everyone grows old and dies, nobody is reborn
  p.spawnCount = 0;
  for (int step = 0; step < 80; ++step) render::simulateParticlesCpu(ps, p);
  CHECK(aliveCount(ps) == 0);

  // the ground: dropped from 1 m, a particle never ends up below it and bounces back up
  std::vector<render::ParticleState> one(1);
  render::ParticleSimParams g;
  g.capacity = 1;
  g.emitter[3] = glm::vec4(0, 1, 0, 1);
  g.speed = {0.0f, 0.0f};
  g.life = {10.0f, 10.0f};
  g.acceleration = {0, -10, 0};
  g.collision = render::ParticleCollision::Ground;
  g.bounce = 0.5f;
  g.dt = 1.0f / 120.0f;
  g.spawnCount = 1;
  render::simulateParticlesCpu(one, g);
  g.spawnCount = 0;
  bool wentUpAgain = false;
  float lowest = 10.0f;
  for (int step = 0; step < 240; ++step) {
    render::simulateParticlesCpu(one, g);
    lowest = std::min(lowest, one[0].position.y);
    if (one[0].velocity.y > 0.5f) wentUpAgain = true;
  }
  CHECK(lowest >= -1e-4f && wentUpAgain);
}

TEST_CASE(the_cpu_step_in_2d_stays_flat) {
  std::vector<render::ParticleState> ps(200);
  render::ParticleSimParams p;
  p.capacity = 200;
  p.planar = true;
  p.up = -1.0f;
  p.shape = render::ParticleShape::Sphere;  // a disc in 2D
  p.shapeSize = glm::vec3{50.0f};
  p.direction = {0, -1, 0};
  p.spread = 0.5f;
  p.speed = {100.0f, 200.0f};
  p.life = {1.0f, 2.0f};
  p.size = {8.0f, 8.0f};
  p.acceleration = {0, 300, 0};
  p.noiseStrength = 40.0f;
  p.noiseFrequency = 0.01f;
  p.dt = 1.0f / 60.0f;
  p.spawnCount = 200;
  render::simulateParticlesCpu(ps, p);
  p.spawnCount = 0;
  for (int step = 0; step < 30; ++step) {
    p.time += p.dt;
    render::simulateParticlesCpu(ps, p);
  }
  int alive = 0, flat = 0, moved = 0;
  for (const auto& s : ps) {
    alive += s.alive() ? 1 : 0;
    flat += near(s.position.z, 0.0f) && near(s.velocity.z, 0.0f) ? 1 : 0;  // turbulence does not push out of the plane
    moved += glm::length(glm::vec2(s.velocity)) > 1.0f ? 1 : 0;
  }
  CHECK(alive == 200 && flat == 200 && moved == 200);
  // born inside the disc
  std::vector<render::ParticleState> fresh(200);
  p.spawnCount = 200;
  p.speed = {0.0f, 0.0f};
  p.dt = 0.0f;
  render::simulateParticlesCpu(fresh, p);
  int inside = 0;
  for (const auto& s : fresh) inside += glm::length(glm::vec2(s.position)) <= 50.01f && near(s.position.z, 0.0f) ? 1 : 0;
  CHECK(inside == 200);
}
