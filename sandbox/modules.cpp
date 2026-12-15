#include "modules.h"

#include "module_editors.h"

#if DEVIBE_MODULE_2D
#include "devibe/d2/nodes_2d.h"
#endif
#if DEVIBE_MODULE_UI
#include "devibe/ui_nodes/controls.h"
#endif
#if DEVIBE_MODULE_ANIMATION
#include "devibe/anim/animation.h"
#endif
#if DEVIBE_MODULE_AUDIO
#include <memory>

#include "devibe/audio/audio.h"
#endif
#if DEVIBE_MODULE_COLLISION
#include <cstdio>
#include <filesystem>

#include "devibe/collision/collision.h"
#endif
#if DEVIBE_MODULE_PARTICLES
#include <memory>

#include "devibe/particles/particles.h"
#endif

namespace sandbox_modules {

void registerAll() {
#if DEVIBE_MODULE_COLLISION
  devibe::collision::registerModule();
#endif
#if DEVIBE_MODULE_PARTICLES
  devibe::particles::registerModule();
#endif
#if DEVIBE_MODULE_2D
  devibe::d2::registerModule();
#endif
#if DEVIBE_MODULE_UI
  devibe::ui_nodes::registerModule();
#endif
#if DEVIBE_MODULE_ANIMATION
  devibe::anim::registerModule();
#endif
#if DEVIBE_MODULE_AUDIO
  devibe::audio::registerModule();
#endif
}

std::vector<std::string> enabledNames() {
  std::vector<std::string> out;
#if DEVIBE_MODULE_2D
  out.emplace_back("2d");
#endif
#if DEVIBE_MODULE_UI
  out.emplace_back("ui");
#endif
#if DEVIBE_MODULE_ANIMATION
  out.emplace_back("animation");
#endif
#if DEVIBE_MODULE_AUDIO
  out.emplace_back("audio");
#endif
#if DEVIBE_MODULE_COLLISION
  out.emplace_back("collision");
#endif
#if DEVIBE_MODULE_PARTICLES
  out.emplace_back("particles");
#endif
  return out;
}

glm::mat3 camera2D([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] glm::vec2 viewport) {
#if DEVIBE_MODULE_2D
  return devibe::d2::cameraTransform(tree, viewport);
#else
  return glm::mat3{1.0f};
#endif
}

std::vector<std::string> uiPointer([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const Pointer& p) {
#if DEVIBE_MODULE_UI
  devibe::ui_nodes::PointerState s;
  s.position = p.position;
  s.down = p.down;
  s.pressed = p.pressed;
  s.released = p.released;
  return devibe::ui_nodes::processPointer(tree, s);
#else
  return {};
#endif
}

bool pointerOverUi([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] glm::vec2 position) {
#if DEVIBE_MODULE_UI
  return devibe::ui_nodes::pointerOverUi(tree, position);
#else
  return false;
#endif
}

void resetUi() {
#if DEVIBE_MODULE_UI
  devibe::ui_nodes::resetInteraction();
#endif
}

#if DEVIBE_MODULE_ANIMATION
namespace {
devibe::anim::Animator& animator() {
  static devibe::anim::Animator a;
  return a;
}
}  // namespace
#endif

void animStart([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_ANIMATION
  animator().start(tree);
#endif
}

std::vector<std::string> animStep([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt, bool& changed) {
  changed = false;
  std::vector<std::string> out;
#if DEVIBE_MODULE_ANIMATION
  for (const auto& e : animator().step(tree, dt)) out.push_back(e.name + ": " + e.what);
  changed = !animator().changed().empty();
#endif
  return out;
}

void animStop() {
#if DEVIBE_MODULE_ANIMATION
  animator().stop();
#endif
}

#if DEVIBE_MODULE_AUDIO
namespace {
std::unique_ptr<devibe::audio::AudioPlayer>& audioPlayer() {
  static std::unique_ptr<devibe::audio::AudioPlayer> p;
  return p;
}
}  // namespace
#endif

void audioInit([[maybe_unused]] bool silent, [[maybe_unused]] const std::string& projectDir) {
#if DEVIBE_MODULE_AUDIO
  auto& p = audioPlayer();
  if (!p) p = std::make_unique<devibe::audio::AudioPlayer>(silent);
  p->setRoot(projectDir);
#endif
}

void audioStart([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) p->start(tree);
#endif
}

void audioUpdate([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] glm::vec3 listenerPos,
                 [[maybe_unused]] glm::vec3 listenerForward) {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) p->update(tree, listenerPos, listenerForward);
#endif
}

void audioStop() {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) p->stopAll();
#endif
}

bool audioPlay([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::NodeId id) {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) return p->play(tree, id);
#endif
  return false;
}

bool audioPlaying([[maybe_unused]] devibe::nodes::NodeId id) {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) return p->playing(id);
#endif
  return false;
}

std::string audioError() {
#if DEVIBE_MODULE_AUDIO
  if (auto& p = audioPlayer()) return p->lastError();
#endif
  return {};
}

// ---------------------------------------------------------------- collision

#if DEVIBE_MODULE_COLLISION
namespace {
devibe::collision::SceneCollision& sceneCollision() {
  static devibe::collision::SceneCollision s;
  return s;
}
std::vector<std::string>& eventLog() {
  static std::vector<std::string> log;
  return log;
}
}  // namespace
#endif

void collisionLoadSettings([[maybe_unused]] const std::string& projectDir) {
#if DEVIBE_MODULE_COLLISION
  namespace fs = std::filesystem;
  std::string error;
  const fs::path file = fs::path(std::u8string(projectDir.begin(), projectDir.end())) / "collision.json";
  if (!devibe::collision::Settings::project().loadFile(file, &error))
    std::fprintf(stderr, "[Collision] collision.json: %s\n", error.c_str());
#endif
}

void collisionSync([[maybe_unused]] const devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_COLLISION
  sceneCollision().sync(tree);
#endif
}

void collisionReset() {
#if DEVIBE_MODULE_COLLISION
  sceneCollision().clear();
  eventLog().clear();
#endif
}

glm::vec3 collisionMovePlayer([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] glm::vec3 from, glm::vec3 to) {
#if DEVIBE_MODULE_COLLISION
  namespace col = devibe::collision;
  col::SceneCollision& sc = sceneCollision();
  for (const devibe::nodes::Node* n : tree.all()) {
    if (n->type() != "Player3D") continue;
    const col::BodyId id = sc.bodyOf(n->id());
    const col::Body* body = sc.world().find(id);
    if (!body || !col::hasQuery(body->enabled)) return to;
    // the capsule stands on the feet position
    const glm::vec3 up{0.0f, body->shape.halfHeight, 0.0f};
    col::Pose pose = body->pose;
    pose.position = from + up;
    sc.world().setPose(id, pose);
    return sc.world().moveAndSlide(id, to - from).position - up;
  }
#endif
  return to;
}

std::vector<std::string> collisionStep() {
  std::vector<std::string> out;
#if DEVIBE_MODULE_COLLISION
  std::vector<devibe::collision::Event> events;
  sceneCollision().world().step(events);
  for (const auto& e : events) {
    out.push_back(devibe::collision::eventText(e));
    eventLog().push_back(out.back());
  }
#endif
  return out;
}

const std::vector<std::string>& collisionEventLog() {
#if DEVIBE_MODULE_COLLISION
  return eventLog();
#else
  static const std::vector<std::string> none;
  return none;
#endif
}

std::vector<DebugLine> collisionLines([[maybe_unused]] bool space2D, [[maybe_unused]] bool all, [[maybe_unused]] devibe::nodes::NodeId selected) {
  std::vector<DebugLine> out;
#if DEVIBE_MODULE_COLLISION
  namespace col = devibe::collision;
  const col::Space space = space2D ? col::Space::Canvas2D : col::Space::World3D;
  for (const col::Body& b : sceneCollision().world().bodies()) {
    if (b.space != space) continue;
    const bool isSelected = selected != devibe::nodes::kNoNode && b.node == selected;
    if (!all && !isSelected) continue;
    // color by what it does: gray = off, green = lets things through (overlap), pink = blocks (Unreal's shape color)
    glm::vec4 color{0.87f, 0.58f, 0.62f, 1.0f};
    bool blocksSomething = false;
    for (const col::Response r : b.responses) blocksSomething = blocksSomething || r == col::Response::Block;
    if (b.enabled == col::Enabled::NoCollision) color = {0.5f, 0.5f, 0.5f, 0.6f};
    else if (!blocksSomething) color = {0.55f, 0.76f, 0.29f, 1.0f};
    else if (b.channel == col::Pawn) color = {0.15f, 0.73f, 1.0f, 1.0f};
    if (isSelected) color = {1.0f, 0.86f, 0.1f, 1.0f};
    const std::vector<glm::vec3> pts = col::wireframe(b.shape, b.pose, 16);
    for (std::size_t i = 0; i + 1 < pts.size(); i += 2) out.push_back({pts[i], pts[i + 1], color});
  }
#endif
  return out;
}

TraceResult collisionTrace([[maybe_unused]] glm::vec3 start, [[maybe_unused]] glm::vec3 end, [[maybe_unused]] const std::string& channel,
                           [[maybe_unused]] bool space2D) {
  TraceResult out;
#if DEVIBE_MODULE_COLLISION
  namespace col = devibe::collision;
  const int ch = col::Settings::project().channelIndex(channel.empty() ? std::string("Visibility") : channel);
  if (ch < 0) {
    out.error = "そのチャンネルはありません: " + channel;
    return out;
  }
  const auto hit = sceneCollision().world().lineTrace(start, end, col::Query::onChannel(ch, 0, space2D ? col::Space::Canvas2D : col::Space::World3D));
  if (hit) {
    out.hit = true;
    out.name = hit->name;
    out.point = hit->impactPoint;
    out.normal = hit->normal;
    out.distance = hit->distance;
  }
#else
  out.error = "collision モジュールが入っていません";
#endif
  return out;
}

int collisionOverlapping([[maybe_unused]] devibe::nodes::NodeId a, [[maybe_unused]] devibe::nodes::NodeId b) {
#if DEVIBE_MODULE_COLLISION
  const auto ia = sceneCollision().bodyOf(a), ib = sceneCollision().bodyOf(b);
  if (ia == devibe::collision::kNoBody || ib == devibe::collision::kNoBody) return -1;
  return sceneCollision().world().overlapping(ia, ib) ? 1 : 0;
#else
  return -1;
#endif
}

int collisionBodyCount() {
#if DEVIBE_MODULE_COLLISION
  return static_cast<int>(sceneCollision().world().bodies().size());
#else
  return 0;
#endif
}

// ---------------------------------------------------------------- particles

#if DEVIBE_MODULE_PARTICLES
namespace {
std::unique_ptr<devibe::particles::ParticleSystems>& particleSystems() {
  static std::unique_ptr<devibe::particles::ParticleSystems> p;
  return p;
}
devibe::render::Renderer*& particleRenderer() {
  static devibe::render::Renderer* r = nullptr;
  return r;
}
}  // namespace
#endif

void particlesInit([[maybe_unused]] devibe::render::Renderer& renderer, [[maybe_unused]] const std::string& projectDir) {
#if DEVIBE_MODULE_PARTICLES
  auto& p = particleSystems();
  p = std::make_unique<devibe::particles::ParticleSystems>(renderer);
  p->setProjectDir(projectDir);
  particleRenderer() = &renderer;
#endif
}

void particlesShutdown() {
#if DEVIBE_MODULE_PARTICLES
  particleSystems().reset();
  particleRenderer() = nullptr;
#endif
}

void particlesStart() {
#if DEVIBE_MODULE_PARTICLES
  if (auto& p = particleSystems()) p->start();
#endif
}

void particlesUpdate([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt, [[maybe_unused]] bool preview) {
#if DEVIBE_MODULE_PARTICLES
  if (auto& p = particleSystems()) p->update(tree, dt, preview);
#endif
}

void particlesDraw3D([[maybe_unused]] const devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_PARTICLES
  if (auto& p = particleSystems()) p->draw3D(tree);
#endif
}

void particlesDraw2D([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] const glm::mat3& canvasToFramebuffer,
                     [[maybe_unused]] bool front) {
#if DEVIBE_MODULE_PARTICLES
  if (auto& p = particleSystems()) p->draw2D(tree, canvasToFramebuffer, front);
#endif
}

bool particlesRestart([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::NodeId system) {
#if DEVIBE_MODULE_PARTICLES
  if (auto& p = particleSystems()) return p->restart(tree, system);
#endif
  return false;
}

ParticleStats particlesStats([[maybe_unused]] devibe::nodes::NodeId emitter) {
  ParticleStats out;
#if DEVIBE_MODULE_PARTICLES
  auto& p = particleSystems();
  if (!p) return out;
  const std::vector<devibe::render::ParticleState> all = p->readback(emitter);
  if (all.empty()) return out;
  out.known = true;
  out.capacity = static_cast<int>(all.size());
  glm::vec3 sum{0.0f};
  for (const devibe::render::ParticleState& s : all) {
    if (!s.alive()) continue;
    if (out.alive == 0) out.lowest = out.highest = s.position;
    out.lowest = glm::min(out.lowest, s.position);
    out.highest = glm::max(out.highest, s.position);
    sum += s.position;
    ++out.alive;
  }
  if (out.alive > 0) out.center = sum / static_cast<float>(out.alive);
#endif
  return out;
}

std::string particlesSelfCheck() {
#if DEVIBE_MODULE_PARTICLES
  if (particleRenderer()) return devibe::particles::selfCheck(*particleRenderer());
  return "パーティクルの準備ができていません";
#else
  return "particles モジュールが入っていません";
#endif
}

std::vector<EffectTemplate> effectTemplates() {
  std::vector<EffectTemplate> out;
#if DEVIBE_MODULE_PARTICLES
  namespace pt = devibe::particles;
  for (int i = 1; i < static_cast<int>(pt::Template::Count); ++i) {
    const pt::Template t = static_cast<pt::Template>(i);
    out.push_back({pt::templateName(t), pt::templateLabelJa(t)});
  }
#endif
  return out;
}

devibe::nodes::Node* createEffect([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::Node* parent,
                                  [[maybe_unused]] const std::string& id, [[maybe_unused]] bool make2D) {
#if DEVIBE_MODULE_PARTICLES
  namespace pt = devibe::particles;
  const pt::Template t = pt::templateFromName(id);
  if (t == pt::Template::None) return nullptr;
  return pt::createEffect(tree, parent, t, make2D);
#else
  return nullptr;
#endif
}

void nodeCreated([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::Node& node) {
#if DEVIBE_MODULE_PARTICLES
  // a bare particle system would show nothing: give it a first emitter (the default: a small fountain)
  if (devibe::particles::isSystem(node)) {
    bool hasEmitter = false;
    for (const auto& c : node.children()) hasEmitter = hasEmitter || devibe::particles::isEmitter(*c);
    if (!hasEmitter) tree.create(devibe::particles::is2D(node) ? "ParticleEmitter2D" : "ParticleEmitter3D", &node, "Emitter");
  }
#endif
}

// ---------------------------------------------------------------- editor screens of the modules

bool inspectorExtras([[maybe_unused]] devibe::nodes::Node& node, [[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] bool ja) {
  bool done = false;
#if DEVIBE_MODULE_PARTICLES
  done |= detail::particlesInspector(node, tree, ja);
#endif
#if DEVIBE_MODULE_COLLISION
  done |= detail::collisionInspector(node, ja);
#endif
  return done;
}

void collisionSettingsWindow(bool* open, [[maybe_unused]] bool ja, [[maybe_unused]] const std::string& projectDir) {
#if DEVIBE_MODULE_COLLISION
  detail::collisionSettings(open, ja, projectDir);
#else
  if (open) *open = false;
#endif
}

}  // namespace sandbox_modules
