#include "modules.h"

#include <imgui.h>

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
#if DEVIBE_MODULE_SEQUENCER
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "devibe/nodes/transform.h"
#include "devibe/sequencer/sequencer.h"
#endif
#if DEVIBE_MODULE_MATERIAL
#include <filesystem>
#include <memory>

#include "devibe/canvas/canvas.h"
#include "devibe/material/material.h"
#include "devibe/scene/scene_world.h"
#endif
#if DEVIBE_MODULE_CHASE
#include "devibe/chase/chase_nodes.h"
#endif
#if DEVIBE_MODULE_STATETREE
#include <cstdio>

#include "devibe/statetree/state_tree.h"
#endif

namespace sandbox_modules {

void registerAll() {
#if DEVIBE_MODULE_MATERIAL
  devibe::material::registerModule();
#endif
#if DEVIBE_MODULE_COLLISION
  devibe::collision::registerModule();
#endif
#if DEVIBE_MODULE_PARTICLES
  devibe::particles::registerModule();
#endif
#if DEVIBE_MODULE_SEQUENCER
  devibe::sequencer::registerModule();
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
#if DEVIBE_MODULE_STATETREE
  devibe::statetree::registerModule();
#endif
#if DEVIBE_MODULE_CHASE
  devibe::chase::registerModule();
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
#if DEVIBE_MODULE_SEQUENCER
  out.emplace_back("sequencer");
#endif
#if DEVIBE_MODULE_MATERIAL
  out.emplace_back("material");
#endif
#if DEVIBE_MODULE_STATETREE
  out.emplace_back("statetree");
#endif
#if DEVIBE_MODULE_CHASE
  out.emplace_back("chase");
#endif
  return out;
}

namespace {
int& keyboardFrame() {
  static int frame = -100;
  return frame;
}
}  // namespace

// A panel asks for the keyboard while it draws; the scene's shortcuts are read in the update of
// the next frame, so the wish holds for that frame too.
void takeKeyboard() { keyboardFrame() = ImGui::GetFrameCount(); }
bool keyboardTaken() { return ImGui::GetFrameCount() - keyboardFrame() <= 1; }

glm::mat3 camera2D([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] glm::vec2 viewport) {
#if DEVIBE_MODULE_2D
  // the scene's 2D camera - unless a playing sequence's camera cut chooses another one
  return sequencerCamera2D(tree, devibe::d2::cameraTransform(tree, viewport), viewport);
#else
  return sequencerCamera2D(tree, glm::mat3{1.0f}, viewport);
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

bool animPlay([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::NodeId id) {
#if DEVIBE_MODULE_ANIMATION
  return animator().play(tree, id);
#else
  return false;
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
// Pairs of nodes whose shapes began to overlap, until the sequencer has looked at them
// (a sequence can start when something enters a shape).
std::vector<std::pair<devibe::nodes::NodeId, devibe::nodes::NodeId>>& newOverlaps() {
  static std::vector<std::pair<devibe::nodes::NodeId, devibe::nodes::NodeId>> pairs;
  return pairs;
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
  newOverlaps().clear();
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
    if (e.type == devibe::collision::Event::Type::BeginOverlap && newOverlaps().size() < 4096) newOverlaps().emplace_back(e.nodeA, e.nodeB);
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

const char* panelForNode([[maybe_unused]] const devibe::nodes::Node& node) {
#if DEVIBE_MODULE_SEQUENCER
  if (devibe::sequencer::isSequence(node)) return kSequencerWindowId;
#endif
  return nullptr;
}

void nodeCreated([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::Node& node, [[maybe_unused]] const ViewPose* view) {
#if DEVIBE_MODULE_SEQUENCER
  // a new camera shows what the 3D view shows now (then it is moved like any node)
  if (view && devibe::sequencer::isCamera3D(node)) {
    devibe::sequencer::CameraPose pose;
    pose.position = view->position;
    pose.forward = view->forward;
    pose.fovDegrees = std::clamp(view->fovDeg, 5.0f, 120.0f);
    pose.focusDistance = std::clamp(view->focusDistance, 0.1f, 300.0f);
    devibe::sequencer::setPose(node, pose);
  }
#endif
#if DEVIBE_MODULE_PARTICLES
  // a bare particle system would show nothing: give it a first emitter (the default: a small fountain)
  if (devibe::particles::isSystem(node)) {
    bool hasEmitter = false;
    for (const auto& c : node.children()) hasEmitter = hasEmitter || devibe::particles::isEmitter(*c);
    if (!hasEmitter) tree.create(devibe::particles::is2D(node) ? "ParticleEmitter2D" : "ParticleEmitter3D", &node, "Emitter");
  }
#endif
}

bool nodePathChanged([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const std::string& before,
                     [[maybe_unused]] const std::string& after) {
#if DEVIBE_MODULE_SEQUENCER
  if (before != after) return devibe::sequencer::retargetAll(tree, before, after) > 0;
#endif
  return false;
}

// ---------------------------------------------------------------- sequencer

#if DEVIBE_MODULE_SEQUENCER
namespace {
namespace sq = devibe::sequencer;

sq::Player& sequencePlayer() {
  static sq::Player p;
  return p;
}

sq::CameraPose toPose(const ViewPose& v) { return {v.position, v.forward, v.fovDeg, v.focusDistance}; }
ViewPose toView(const sq::CameraPose& p) { return {p.position, p.forward, p.fovDegrees, p.focusDistance}; }

// What a camera state asks for, as one pose: a camera, or a place on the glide between two.
// A cut to "no camera" means the game's / the editor's own one (`own`). Empty: just use `own`.
std::optional<ViewPose> poseOfState(const devibe::nodes::SceneTree& tree, const sq::CameraState& s, const ViewPose& own) {
  if (!s.active) return std::nullopt;
  auto poseOfCamera = [&](devibe::nodes::NodeId id) -> std::optional<sq::CameraPose> {
    const devibe::nodes::Node* n = tree.find(id);
    if (n && sq::isCamera3D(*n)) return sq::poseOf(*n);
    return std::nullopt;
  };
  const std::optional<sq::CameraPose> to = poseOfCamera(s.camera);
  if (s.blend >= 1.0f) return to ? std::optional<ViewPose>(toView(*to)) : std::nullopt;
  const std::optional<sq::CameraPose> from = poseOfCamera(s.previous);
  if (!to && !from) return std::nullopt;
  return toView(sq::mixPoses(from ? *from : toPose(own), to ? *to : toPose(own), s.blend));
}
}  // namespace

bool detail::setOff(devibe::nodes::SceneTree& tree, devibe::nodes::Node& target, bool play) {
  // an effect starts again (named by one of its emitters: the whole system) - this shows while editing too
  const devibe::nodes::Node* system = &target;
#if DEVIBE_MODULE_PARTICLES
  if (devibe::particles::isEmitter(target) && target.parent()) system = target.parent();
#endif
  if (particlesRestart(tree, system->id())) return true;
  if (!play) return false;  // sounds, tweens, timers and other sequences only run in the game
  if (sq::isSequence(target)) return sequencePlayer().play(tree, target.id());
  return audioPlay(tree, target.id()) || animPlay(tree, target.id());
}
#endif

void sequencerStart([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_SEQUENCER
  sequencePlayer().start(tree);
#endif
}

std::vector<std::string> sequencerStep([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt, bool& changed) {
  changed = false;
  std::vector<std::string> out;
#if DEVIBE_MODULE_SEQUENCER
  sq::Player& player = sequencePlayer();
#if DEVIBE_MODULE_COLLISION
  // something entered a shape since the last step: the sequences waiting for that shape start
  for (const auto& [a, b] : newOverlaps()) player.overlapBegan(tree, a, b);
  newOverlaps().clear();
#endif
  for (const sq::PlayerEvent& e : player.step(tree, dt)) {
    out.push_back(sq::eventText(e));
    if (e.kind != sq::PlayerEvent::Kind::Trigger) continue;
    devibe::nodes::Node* target = tree.find(e.target);
    if (!target) out.back() += "（そのノードが見つかりません）";
    else if (!detail::setOff(tree, *target, true)) out.back() += "（きっかけで動く種類のノードではありません）";
  }
  changed = !player.changed().empty();
#endif
  return out;
}

void sequencerStop() {
#if DEVIBE_MODULE_SEQUENCER
  sequencePlayer().clear();
#endif
}

bool sequencerPlay([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::NodeId sequence, [[maybe_unused]] float fromTime) {
#if DEVIBE_MODULE_SEQUENCER
  return sequencePlayer().play(tree, sequence, fromTime);
#else
  return false;
#endif
}

bool sequencerStopOne([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::NodeId sequence) {
#if DEVIBE_MODULE_SEQUENCER
  if (!sequencePlayer().playing(sequence)) return false;
  sequencePlayer().stop(tree, sequence);
  return true;
#else
  return false;
#endif
}

float sequencerTime([[maybe_unused]] devibe::nodes::NodeId sequence) {
#if DEVIBE_MODULE_SEQUENCER
  return sequencePlayer().time(sequence);
#else
  return -1.0f;
#endif
}

bool sequencerBlocksInput([[maybe_unused]] const devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_SEQUENCER
  return sequencePlayer().blocksInput(tree);
#else
  return false;
#endif
}

float sequencerFade([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] bool play) {
#if DEVIBE_MODULE_SEQUENCER
  if (play) return sequencePlayer().fade();
  detail::SequencerEdit& e = detail::sequencerEdit();
  const devibe::nodes::Node* seq = e.showing ? e.node(tree) : nullptr;
  return seq ? sq::fadeAt(e.data(*seq), e.time) : 0.0f;
#else
  return 0.0f;
#endif
}

std::optional<ViewPose> sequencerCamera([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] const ViewPose& own,
                                        [[maybe_unused]] bool play) {
#if DEVIBE_MODULE_SEQUENCER
  if (play) {
    if (auto pose = poseOfState(tree, sequencePlayer().camera(tree), own)) return pose;
    if (const devibe::nodes::Node* current = tree.find(sq::currentCamera3D(tree))) return toView(sq::poseOf(*current));
    return std::nullopt;
  }
  detail::SequencerEdit& e = detail::sequencerEdit();
  // a camera the view is locked to ("look through this camera") comes before the timeline's cuts
  if (e.pilot != devibe::nodes::kNoNode) {
    const devibe::nodes::Node* cam = tree.find(e.pilot);
    if (cam && sq::isCamera3D(*cam)) return toView(sq::poseOf(*cam));
    e.pilot = devibe::nodes::kNoNode;  // it is gone
  }
  const devibe::nodes::Node* seq = e.showing && e.throughCamera ? e.node(tree) : nullptr;
  if (seq) return poseOfState(tree, sq::cameraAt(e.data(*seq), tree, e.time), own);
#endif
  return std::nullopt;
}

glm::mat3 sequencerCamera2D([[maybe_unused]] const devibe::nodes::SceneTree& tree, const glm::mat3& own, [[maybe_unused]] glm::vec2 viewport) {
#if DEVIBE_MODULE_SEQUENCER
  const sq::CameraState s = sequencePlayer().camera(tree);
  if (!s.active) return own;
  auto poseOfCamera = [&](devibe::nodes::NodeId id) -> std::optional<sq::CameraPose2D> {
    const devibe::nodes::Node* n = tree.find(id);
    if (n && sq::isCamera2D(*n)) return sq::pose2DOf(*n);
    return std::nullopt;
  };
  const std::optional<sq::CameraPose2D> to = poseOfCamera(s.camera);
  if (s.blend >= 1.0f) return to ? sq::canvasTransform(*to, viewport) : own;
  const std::optional<sq::CameraPose2D> from = poseOfCamera(s.previous);
  if (!to && !from) return own;
  // the usual camera as a pose: the canvas point it puts in the middle of the screen, and its zoom
  sq::CameraPose2D usual;
  usual.position = glm::vec2(glm::inverse(own) * glm::vec3(viewport * 0.5f, 1.0f));
  usual.zoom = {glm::length(glm::vec2(own[0])), glm::length(glm::vec2(own[1]))};
  return sq::canvasTransform(sq::mixPoses(from ? *from : usual, to ? *to : usual, s.blend), viewport);
#else
  return own;
#endif
}

bool sequencerSuspend([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_SEQUENCER
  detail::SequencerEdit& e = detail::sequencerEdit();
  if (!e.preview.active() || e.preview.suspended()) return false;
  e.preview.suspend(tree);
  return !e.preview.changed().empty();
#else
  return false;
#endif
}

bool sequencerResume([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_SEQUENCER
  detail::SequencerEdit& e = detail::sequencerEdit();
  if (!e.preview.active() || !e.preview.suspended()) return false;
  if (!e.showing || !e.node(tree)) {  // the sequence went away meanwhile (deleted, undone): nothing to show
    e.hide(tree);
    return false;
  }
  e.preview.resume(tree);
  return true;
#else
  return false;
#endif
}

std::string sequencerBeforeCommit([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_SEQUENCER
  detail::SequencerEdit& e = detail::sequencerEdit();
  if (!e.preview.active() || e.preview.suspended()) return {};
  if (e.autoKey) {
    const int keys = e.preview.keyChanges(tree, true);
    if (keys > 0) return "キーを打ちました（自動キー: " + std::to_string(keys) + " 個）";
  } else if (e.preview.keyChanges(tree, false) > 0) {
    return "動かした値はまだキーになっていません（タイムラインの「キー」で打てます。時間を動かすと元に戻ります）";
  }
#endif
  return {};
}

void sequencerTreeReplaced() {
#if DEVIBE_MODULE_SEQUENCER
  detail::sequencerEdit().preview.treeReplaced();
#endif
}

bool sequencerEndPreview([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] bool otherScene) {
#if DEVIBE_MODULE_SEQUENCER
  detail::SequencerEdit& e = detail::sequencerEdit();
  const bool moved = e.hide(tree);
  e.pilot = devibe::nodes::kNoNode;
  if (otherScene) {
    e.sequence = devibe::nodes::kNoNode;
    e.time = 0.0f;
  }
  return moved;
#else
  return false;
#endif
}

bool sequencerEditUpdate([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt) {
#if DEVIBE_MODULE_SEQUENCER
  detail::SequencerEdit& e = detail::sequencerEdit();
  devibe::nodes::Node* seq = e.node(tree);
  if (!seq || !e.showing) return e.hide(tree);
  if (e.preview.suspended()) return false;
  const float duration = std::max(0.01f, seq->getFloat("duration"));
  if (e.playing) {
    const float before = e.time;
    e.time += std::max(0.0f, dt) * seq->getFloat("speed");
    bool wrapped = false;
    if (e.time >= duration) {
      if (e.loop) {
        e.time = std::fmod(e.time, duration);
        wrapped = true;
      } else {
        e.time = duration;
        e.playing = false;
      }
    }
    // effects the playhead passes start again, so a cutscene's effects can be seen while editing
    for (const sq::Trigger& t : e.data(*seq).triggers) {
      const bool passed = wrapped ? (t.time > before || t.time <= e.time) : (t.time > before && t.time <= e.time);
      if (!passed) continue;
      if (devibe::nodes::Node* target = tree.findByPath(t.target); target && !t.target.empty()) detail::setOff(tree, *target, false);
    }
    e.refresh = true;
  }
  e.time = std::clamp(e.time, 0.0f, duration);
  if (!e.refresh && e.preview.active() && e.preview.sequence() == e.sequence && e.preview.time() == e.time) return false;
  e.refresh = false;
  e.preview.show(tree, e.sequence, e.time);
  return !e.preview.changed().empty();
#else
  return false;
#endif
}

std::string sequencerShownText([[maybe_unused]] const devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_SEQUENCER
  detail::SequencerEdit& e = detail::sequencerEdit();
  std::string out;
  if (const devibe::nodes::Node* cam = tree.find(e.pilot); cam && sq::isCamera3D(*cam)) out = "カメラ「" + cam->name() + "」の絵を表示中";
  if (const devibe::nodes::Node* seq = e.showing ? e.node(tree) : nullptr) {
    char text[200];
    std::snprintf(text, sizeof(text), "シーケンス「%s」の %.2f 秒を表示中", seq->name().c_str(), static_cast<double>(e.time));
    out += (out.empty() ? "" : " ・ ") + std::string(text);
    if (e.throughCamera && e.pilot == devibe::nodes::kNoNode) out += "（カメラカットの絵）";
  }
  return out;
#else
  return {};
#endif
}

std::vector<DebugLine> sequencerLines([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::NodeId selected,
                                      [[maybe_unused]] float aspect) {
  std::vector<DebugLine> out;
#if DEVIBE_MODULE_SEQUENCER
  for (const devibe::nodes::Node* n : tree.all()) {
    if (!sq::isCamera3D(*n) || !devibe::nodes::isVisibleInTree(*n)) continue;
    const bool isSelected = n->id() == selected;
    const sq::CameraPose p = sq::poseOf(*n);
    // the picture's right and up (the view keeps the horizon level)
    glm::vec3 right = glm::cross(p.forward, glm::vec3{0.0f, 1.0f, 0.0f});
    right = glm::dot(right, right) < 1e-8f ? glm::vec3{1.0f, 0.0f, 0.0f} : glm::normalize(right);
    const glm::vec3 up = glm::cross(right, p.forward);
    // the selected camera shows its view out to what it looks at; the others a small pyramid
    const float depth = isSelected ? std::clamp(p.focusDistance, 0.6f, 6.0f) : 0.7f;
    const float h = std::tan(glm::radians(std::clamp(p.fovDegrees, 1.0f, 170.0f)) * 0.5f) * depth, w = h * std::max(0.1f, aspect);
    const glm::vec3 c = p.position + p.forward * depth;
    const glm::vec3 corner[4] = {c - right * w - up * h, c + right * w - up * h, c + right * w + up * h, c - right * w + up * h};
    const glm::vec4 color = isSelected ? glm::vec4{1.0f, 0.86f, 0.1f, 1.0f} : glm::vec4{1.0f, 0.45f, 0.61f, 0.9f};
    for (int i = 0; i < 4; ++i) {
      out.push_back({p.position, corner[i], color});
      out.push_back({corner[i], corner[(i + 1) % 4], color});
    }
    const glm::vec3 roof = c + up * (h * 1.4f);  // a small roof says which side is up
    out.push_back({corner[3], roof, color});
    out.push_back({roof, corner[2], color});
  }
#endif
  return out;
}

ConsoleResult sequencerConsole([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const std::vector<std::string>& a,
                               [[maybe_unused]] bool play, [[maybe_unused]] const ViewPose& view) {
#if DEVIBE_MODULE_SEQUENCER
  return detail::sequencerConsole(tree, a, play, view);
#else
  ConsoleResult r;
  r.ok = false;
  r.lines.emplace_back("sequencer モジュールが入っていません");
  return r;
#endif
}

bool hasSequencer() {
#if DEVIBE_MODULE_SEQUENCER
  return true;
#else
  return false;
#endif
}

void sequencerPanel([[maybe_unused]] EditorHost& host, bool* open) {
#if DEVIBE_MODULE_SEQUENCER
  detail::sequencerPanel(host, open);
#else
  if (open) *open = false;
#endif
}

// ---------------------------------------------------------------- materials

#if DEVIBE_MODULE_MATERIAL
namespace {
std::unique_ptr<devibe::material::Library>& materialLibrary() {
  static std::unique_ptr<devibe::material::Library> lib;
  return lib;
}
}  // namespace

detail::MaterialContext& detail::materialContext() {
  static MaterialContext c;
  return c;
}
#endif

void materialsInit([[maybe_unused]] devibe::render::Renderer& renderer, [[maybe_unused]] const std::string& projectDir,
                   [[maybe_unused]] const PreviewMeshes& meshes) {
#if DEVIBE_MODULE_MATERIAL
  auto& lib = materialLibrary();
  lib = std::make_unique<devibe::material::Library>(renderer);
  lib->setProjectDir(std::filesystem::path(std::u8string(projectDir.begin(), projectDir.end())));
  detail::MaterialContext& c = detail::materialContext();
  c.renderer = &renderer;
  c.library = lib.get();
  c.meshes = meshes;
  devibe::scene::setMaterialResolver([](const std::string& path) { return materialHandle(path); });
#endif
}

void materialsShutdown() {
#if DEVIBE_MODULE_MATERIAL
  devibe::scene::setMaterialResolver(nullptr);
  detail::materialContext() = detail::MaterialContext{};
  materialLibrary().reset();
#endif
}

void materialsAttach([[maybe_unused]] devibe::canvas::CanvasRenderer& canvas) {
#if DEVIBE_MODULE_MATERIAL
  canvas.setMaterialResolver([](const std::string& path) { return materialHandle(path); });
#endif
}

void materialsUpdate([[maybe_unused]] float dt) {
#if DEVIBE_MODULE_MATERIAL
  auto& lib = materialLibrary();
  if (!lib) return;
  detail::materialContext().time += dt;
  static float age = 0.0f;
  age += dt;
  if (age < 1.0f) return;
  age = 0.0f;
  lib->refresh();  // files written by other programs (or by hand) show without restarting
#endif
}

devibe::render::MaterialHandle materialHandle([[maybe_unused]] const std::string& path) {
#if DEVIBE_MODULE_MATERIAL
  if (auto& lib = materialLibrary()) return lib->handle(path);
#endif
  return {};
}

std::vector<MaterialTemplate> materialTemplates() {
  std::vector<MaterialTemplate> out;
#if DEVIBE_MODULE_MATERIAL
  namespace mt = devibe::material;
  for (int i = 0; i < static_cast<int>(mt::Template::Count); ++i)
    out.push_back({mt::templateName(static_cast<mt::Template>(i)), mt::templateLabelJa(static_cast<mt::Template>(i))});
#endif
  return out;
}

std::string materialCreateFile([[maybe_unused]] const std::string& templateId, [[maybe_unused]] const std::string& name, std::string* error) {
#if DEVIBE_MODULE_MATERIAL
  return detail::materialCreateFile(templateId, name, error);
#else
  if (error) *error = "material モジュールが入っていません";
  return {};
#endif
}

std::string materialSelfCheck() {
#if DEVIBE_MODULE_MATERIAL
  return detail::materialSelfCheck();
#else
  return "material モジュールが入っていません";
#endif
}

ConsoleResult materialConsole([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const std::vector<std::string>& a) {
#if DEVIBE_MODULE_MATERIAL
  return detail::materialConsole(tree, a);
#else
  ConsoleResult r;
  r.ok = false;
  r.lines.emplace_back("material モジュールが入っていません");
  return r;
#endif
}

bool hasMaterials() {
#if DEVIBE_MODULE_MATERIAL
  return true;
#else
  return false;
#endif
}

void materialEditor([[maybe_unused]] EditorHost& host, bool* open) {
#if DEVIBE_MODULE_MATERIAL
  detail::materialEditorWindow(host, open);
#else
  if (open) *open = false;
#endif
}

void materialEditorOpen([[maybe_unused]] const std::string& path) {
#if DEVIBE_MODULE_MATERIAL
  detail::materialEditorShow(path);
#endif
}

bool materialEditorWanted() {
#if DEVIBE_MODULE_MATERIAL
  return detail::materialEditorTakeWanted();
#else
  return false;
#endif
}

// ---------------------------------------------------------------- editor screens of the modules

bool inspectorExtras([[maybe_unused]] devibe::nodes::Node& node, [[maybe_unused]] EditorHost& host) {
  bool done = false;
#if DEVIBE_MODULE_MATERIAL
  done |= detail::materialInspector(node, host);
#endif
#if DEVIBE_MODULE_SEQUENCER
  done |= detail::sequencerInspector(node, host);
#endif
#if DEVIBE_MODULE_PARTICLES
  done |= detail::particlesInspector(node, *host.tree, host.ja);
#endif
#if DEVIBE_MODULE_COLLISION
  done |= detail::collisionInspector(node, host.ja);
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

// ---------------------------------------------------------------- chase (the tag game)

#if DEVIBE_MODULE_CHASE
namespace {
devibe::chase::ChaseRunner& chaseRunner() {
  static devibe::chase::ChaseRunner r;
  return r;
}
}  // namespace
#endif

void chaseStart([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] const std::string& projectDir) {
#if DEVIBE_MODULE_CHASE
  chaseRunner().start(tree, projectDir);
#endif
}

std::vector<std::string> chaseStep([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt,
                                   [[maybe_unused]] glm::vec2 moveAxis, bool& changed) {
  changed = false;
#if DEVIBE_MODULE_CHASE
  changed = chaseRunner().active();
  return chaseRunner().step(tree, dt, moveAxis);
#else
  return {};
#endif
}

void chaseStop() {
#if DEVIBE_MODULE_CHASE
  chaseRunner().stop();
#endif
}

// ---------------------------------------------------------------- state trees

void stateTreeStart([[maybe_unused]] devibe::nodes::SceneTree& tree) {
#if DEVIBE_MODULE_STATETREE
  devibe::statetree::playRuntime().start(tree);
#endif
}

std::vector<std::string> stateTreeStep([[maybe_unused]] devibe::nodes::SceneTree& tree, [[maybe_unused]] float dt) {
#if DEVIBE_MODULE_STATETREE
  return devibe::statetree::playRuntime().step(tree, dt);
#else
  return {};
#endif
}

void stateTreeStop() {
#if DEVIBE_MODULE_STATETREE
  devibe::statetree::playRuntime().stop();
#endif
}

bool stateTreeAvailable() {
#if DEVIBE_MODULE_STATETREE
  return true;
#else
  return false;
#endif
}

bool stateTreeView([[maybe_unused]] const devibe::nodes::SceneTree& tree, [[maybe_unused]] devibe::nodes::NodeId treeNode,
                   StateTreeView& out) {
  out = StateTreeView{};
#if DEVIBE_MODULE_STATETREE
  namespace st = devibe::statetree;
  const st::StateTreeRunner* r = st::playRuntime().runner(treeNode);
  st::StateTreeRunner check;  // while editing: read the tree only to find what is wrong
  if (!r) {
    if (!check.build(tree, treeNode)) return false;
    out.problems = check.problems();
    for (const auto& [k, v] : st::parseParameters(tree.find(treeNode)->getString("parameters"))) out.params.emplace_back(k, v);
    return true;
  }
  out.playing = true;
  out.problems = r->problems();
  out.status = st::statusNameJa(r->status());
  out.activeText = r->activePathText();
  for (int s : r->activePath()) {
    const auto& info = r->states()[static_cast<std::size_t>(s)];
    out.active.push_back(info.node);
    out.stateTime[info.node] = r->timeInState(s);
    for (int t : info.tasks) {
      const auto& run = r->taskRun(t);
      char buf[64];
      if (run.status == st::Status::Running) std::snprintf(buf, sizeof(buf), "%s %.1f 秒", st::statusNameJa(run.status), run.elapsed);
      else std::snprintf(buf, sizeof(buf), "%s", st::statusNameJa(run.status));
      out.taskText[r->tasks()[static_cast<std::size_t>(t)].node] = buf;
    }
  }
  for (const auto& [k, v] : r->params()) out.params.emplace_back(k, v);
  out.transitions = r->transitionCount();
  out.totalTime = r->totalTime();
  return true;
#else
  return false;
#endif
}

bool stateTreeSend([[maybe_unused]] devibe::nodes::NodeId treeNode, [[maybe_unused]] const std::string& event) {
#if DEVIBE_MODULE_STATETREE
  if (auto* r = devibe::statetree::playRuntime().ownRunner(treeNode); r && r->running()) {
    r->sendEvent(event);
    return true;
  }
#endif
  return false;
}

}  // namespace sandbox_modules
