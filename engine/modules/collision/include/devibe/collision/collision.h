#pragma once
// Module "collision": who touches what, the way Unreal Engine does it.
//
//   channels   every shape is of one object channel (WorldStatic, WorldDynamic, Pawn, PhysicsBody ...);
//              traces go on trace channels (Visibility, Camera). A project can add its own.
//   responses  per channel: Ignore / Overlap / Block. Between two shapes the weaker answer of the two
//              wins (both must block to block; one ignore is enough to ignore).
//   enabled    NoCollision / QueryOnly (traces, sweeps, overlaps, character movement) / PhysicsOnly /
//              QueryAndPhysics. There are no rigid bodies yet, so PhysicsOnly touches nothing for now.
//   presets    named settings (NoCollision, BlockAll, OverlapAll, Pawn, Trigger ...), each with a note
//              saying what it is for. A project adds its own (collision.json). "Custom" = set by hand.
//   shapes     3D: sphere, box, capsule (and cylinder, cone, ellipsoid, convex for placed objects)
//              2D: circle, box, capsule. The same code: 2D shapes live in their own space, in pixels.
//   queries    line trace, sweep, overlap test, and moveAndSlide for characters
//   events     BeginOverlap / EndOverlap (no position, like Unreal) and Hit (position and normal)
//
// Nodes (registerModule): BoxCollision3D / SphereCollision3D / CapsuleCollision3D and BoxCollision2D /
// CircleCollision2D / CapsuleCollision2D. They work like Unreal's collision components: put one under
// any node and that node (the "actor") gets the shape. Placed blocks get a shape of their own form
// through their "collision_preset".
//
// Turn the module off with -DDEVIBE_MODULE_COLLISION=OFF.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/nodes/node.h"

namespace devibe::collision {

// ---------------------------------------------------------------- channels, answers, presets

enum class Response : std::uint8_t { Ignore, Overlap, Block };
enum class Enabled : std::uint8_t { NoCollision, QueryOnly, PhysicsOnly, QueryAndPhysics };
inline bool hasQuery(Enabled e) { return e == Enabled::QueryOnly || e == Enabled::QueryAndPhysics; }
inline bool hasPhysics(Enabled e) { return e == Enabled::PhysicsOnly || e == Enabled::QueryAndPhysics; }

inline constexpr int kMaxChannels = 32;
// The built-in channels: the same names and order as Unreal's.
enum Channel : int { WorldStatic, WorldDynamic, Pawn, Visibility, Camera, PhysicsBody, Vehicle, Destructible, kFirstCustomChannel };

struct ChannelInfo {
  std::string name;     // "WorldStatic" (saved in files: never rename)
  std::string labelJa;  // what it is, in Japanese
  bool trace = false;   // a trace channel: lines and sweeps go on it, no shape is "of" it
  Response defaultResponse = Response::Block;  // what presets made before the channel existed answer to it
};

using Responses = std::array<Response, kMaxChannels>;
Responses allResponses(Response r);

struct Preset {
  std::string name;         // "BlockAll"
  std::string description;  // what it is for (Japanese). Unreal's advice: always write this down
  Enabled enabled = Enabled::QueryAndPhysics;
  int objectChannel = WorldStatic;
  Responses responses = allResponses(Response::Block);
  bool builtIn = false;
};

inline constexpr const char* kCustomPreset = "Custom";

class Settings {
 public:
  Settings();  // the built-in channels and presets

  const std::vector<ChannelInfo>& channels() const { return channels_; }
  int channelIndex(std::string_view name) const;  // -1 when unknown
  const std::vector<Preset>& presets() const { return presets_; }
  const Preset* preset(std::string_view name) const;
  std::vector<std::string> presetNames(bool withCustom = true) const;
  std::vector<std::string> objectChannelNames() const;

  // The project's own channels and presets. false + *error: name taken, built-in, or no room left.
  bool addChannel(ChannelInfo info, std::string* error = nullptr);
  bool removeChannel(std::string_view name);
  bool setPreset(Preset preset, std::string* error = nullptr);  // adds or replaces (not a built-in one)
  bool removePreset(std::string_view name);

  // collision.json (only what the project added). Reading replaces the project's additions.
  std::string toJson() const;
  bool fromJson(const std::string& text, std::string* error = nullptr);
  bool loadFile(const std::filesystem::path& file, std::string* error = nullptr);  // no file = no additions (true)
  bool saveFile(const std::filesystem::path& file, std::string* error = nullptr) const;

  // The settings the running editor / game uses.
  static Settings& project();

 private:
  std::vector<ChannelInfo> channels_;
  std::vector<Preset> presets_;
};

// The answer between two shapes: the weaker of "what A answers to B's channel" and the reverse.
Response pairResponse(int channelA, const Responses& a, int channelB, const Responses& b);

// Hand-set answers as text, kept in a node property: "*:B,Pawn:O,Visibility:I" (* = every other channel).
std::string responsesToText(const Responses& r, const Settings& settings);
Responses responsesFromText(std::string_view text, const Settings& settings);

const char* responseName(Response r);  // "Ignore" / "Overlap" / "Block"
const char* enabledName(Enabled e);

// ---------------------------------------------------------------- shapes

struct Shape {
  enum class Type : std::uint8_t { Sphere, Box, Capsule, Cylinder, Cone, Ellipsoid, Convex };
  Type type = Type::Sphere;
  float radius = 0.5f;       // Sphere, Capsule
  float halfHeight = 0.5f;   // Capsule: half of the whole height, round ends included. Cylinder / Cone: half height
  glm::vec3 half{0.5f};      // Box: half extents. Ellipsoid: radii. Cylinder / Cone: x and z are the base's radii
  std::vector<glm::vec3> points;  // Convex: its corners (local)

  static Shape sphere(float radius);
  static Shape box(glm::vec3 halfExtents);
  static Shape capsule(float radius, float halfHeight);  // upright: along local Y
  static Shape cylinder(float radiusX, float radiusZ, float halfHeight);
  static Shape cone(float radiusX, float radiusZ, float halfHeight);  // tip up (+Y)
  static Shape ellipsoid(glm::vec3 radii);
  static Shape convex(std::vector<glm::vec3> corners);
};

struct Pose {
  glm::vec3 position{0.0f};
  glm::mat3 basis{1.0f};  // the turn: three unit axes at right angles (no scale)
};

struct Aabb {
  glm::vec3 min{0.0f}, max{0.0f};
  bool overlaps(const Aabb& o) const {
    return min.x <= o.max.x && max.x >= o.min.x && min.y <= o.max.y && max.y >= o.min.y && min.z <= o.max.z && max.z >= o.min.z;
  }
};

// How far apart two shapes are.
struct Separation {
  float distance = 0.0f;      // > 0: apart. <= 0: touching or inside each other (-distance = how deep)
  glm::vec3 normal{0, 1, 0};  // unit, from B toward A (moving A this way gets them apart)
  glm::vec3 pointA{0.0f}, pointB{0.0f};  // the nearest points on the two surfaces
};
// planar: both shapes are 2D (in the XY plane); the way out never leaves that plane.
Separation separation(const Shape& a, const Pose& pa, const Shape& b, const Pose& pb, bool planar = false);
bool overlaps(const Shape& a, const Pose& pa, const Shape& b, const Pose& pb, bool planar = false);
Aabb bounds(const Shape& s, const Pose& p);
// The point of the shape farthest in a direction.
glm::vec3 support(const Shape& s, const Pose& p, glm::vec3 direction);

struct RayHit {
  float distance = 0.0f;
  glm::vec3 point{0.0f}, normal{0, 1, 0};
  bool startInside = false;
};
// direction must be unit length.
std::optional<RayHit> raycast(glm::vec3 origin, glm::vec3 direction, float maxDistance, const Shape& s, const Pose& p);

struct SweepHit {
  float time = 1.0f;          // 0..1 of the way
  glm::vec3 point{0.0f};      // the touched point on B
  glm::vec3 normal{0, 1, 0};  // of B's surface there, toward A
  bool startPenetrating = false;
};
// Moves A by `delta` (no turning) and reports where it first touches B.
std::optional<SweepHit> sweep(const Shape& a, const Pose& pa, glm::vec3 delta, const Shape& b, const Pose& pb, bool planar = false);

// Pairs of points that draw the shape as a wire frame (to show collision in the view).
std::vector<glm::vec3> wireframe(const Shape& s, const Pose& p, int segments = 16);

// ---------------------------------------------------------------- the world

using BodyId = std::uint32_t;
inline constexpr BodyId kNoBody = 0;
enum class Space : std::uint8_t { World3D, Canvas2D };  // 2D shapes and 3D shapes never meet

struct Body {
  BodyId id = kNoBody;
  std::uint64_t node = 0;   // the node the shape comes from
  std::uint64_t actor = 0;  // its owner: shapes of one actor never touch each other
  std::string name;         // for messages
  Space space = Space::World3D;
  Shape shape;
  Pose pose;
  Enabled enabled = Enabled::QueryAndPhysics;
  int channel = WorldStatic;
  Responses responses = allResponses(Response::Block);
  bool overlapEvents = true;  // Unreal's "Generate Overlap Events": both sides must have it
  bool hitEvents = false;     // Unreal's "Simulation Generates Hit Events": one side is enough
  bool terrain = false;       // a placed block: walking over it follows the terrain rules, not moveAndSlide
  std::vector<std::string> tags;
  Aabb aabb;  // kept by the world
  bool hasTag(std::string_view tag) const;
};

// Like Unreal's FHitResult.
struct TraceHit {
  bool blocking = false;          // false: an overlap passed on the way (multi traces)
  bool startPenetrating = false;
  float time = 1.0f;              // 0..1 along the trace
  float distance = 0.0f;
  glm::vec3 location{0.0f};       // where the traced shape's middle is at the hit (line: the same as impactPoint)
  glm::vec3 impactPoint{0.0f};    // the touched point on the surface
  glm::vec3 normal{0, 1, 0};      // of the touched surface, toward the tracer
  BodyId body = kNoBody;
  std::uint64_t node = 0, actor = 0;
  std::string name;
};

// What a trace looks for.
struct Query {
  Space space = Space::World3D;
  // By channel: a shape answers with its response to this channel (Block stops it, Overlap is passed).
  int channel = Visibility;
  // Or as a shape of this kind would see things (set asObject): the rule for two shapes applies.
  bool asObject = false;
  int objectChannel = WorldDynamic;
  Responses responses = allResponses(Response::Block);
  std::uint64_t ignoreActor = 0;  // usually the one who traces
  bool skipTerrain = false;

  static Query onChannel(int channel, std::uint64_t ignoreActor = 0, Space space = Space::World3D);
  static Query likePreset(const Preset& preset, std::uint64_t ignoreActor = 0, Space space = Space::World3D);
};

struct Event {
  enum class Type : std::uint8_t { BeginOverlap, EndOverlap, Hit } type = Type::BeginOverlap;
  BodyId a = kNoBody, b = kNoBody;
  std::uint64_t nodeA = 0, nodeB = 0, actorA = 0, actorB = 0;
  std::string nameA, nameB;
  glm::vec3 point{0.0f}, normal{0.0f};  // Hit only (an overlap has no position)
};
std::string eventText(const Event& e);  // "BeginOverlap: Scene/Trigger <- Scene/Player"

class World {
 public:
  BodyId add(Body body);  // gives it an id (body.id is ignored)
  bool remove(BodyId id);
  void clear();
  const Body* find(BodyId id) const;
  // Changes a body (pose, shape, answers ...) and keeps the world's bookkeeping right.
  bool update(BodyId id, const Body& body);
  bool setPose(BodyId id, const Pose& pose);
  const std::vector<Body>& bodies() const { return bodies_; }

  // ---- queries (Unreal: LineTraceSingle / Multi, SweepSingle, OverlapMulti, IsOverlapping)
  std::optional<TraceHit> lineTrace(glm::vec3 start, glm::vec3 end, const Query& q) const;
  // Every overlap on the way, nearest first, ending with the first block (if any).
  std::vector<TraceHit> lineTraceMulti(glm::vec3 start, glm::vec3 end, const Query& q) const;
  std::optional<TraceHit> sweep(const Shape& shape, const glm::mat3& basis, glm::vec3 start, glm::vec3 end, const Query& q) const;
  // Everything the shape touches there (answer Overlap or Block).
  std::vector<BodyId> overlap(const Shape& shape, const Pose& pose, const Query& q) const;
  bool overlapping(BodyId a, BodyId b) const;

  // ---- movement: moves the body by `delta`, sliding along what blocks it (a character against walls)
  struct MoveResult {
    glm::vec3 position{0.0f};
    std::vector<TraceHit> hits;  // what stopped it on the way
  };
  MoveResult moveAndSlide(BodyId id, glm::vec3 delta, int maxSlides = 4, bool skipTerrain = true);

  // ---- events: overlaps that began or ended since the last step. Hit events of moveAndSlide are added too.
  void step(std::vector<Event>& events);

 private:
  struct PairInfo {
    std::uint64_t nodeA = 0, nodeB = 0, actorA = 0, actorB = 0;
    std::string nameA, nameB;
  };
  Response answer(const Body& body, const Query& q) const;
  int indexOf(BodyId id) const;
  std::vector<Body> bodies_;
  std::unordered_map<BodyId, std::size_t> index_;
  BodyId nextId_ = 1;
  std::set<std::pair<BodyId, BodyId>> overlapping_;
  std::unordered_map<std::uint64_t, PairInfo> pairInfo_;
  std::vector<Event> pending_;
};

// ---------------------------------------------------------------- nodes

void registerModule();  // safe to call more than once

bool isCollisionNode(const nodes::Node& n);       // one of the collision shape nodes
bool hasCollisionSettings(const nodes::Node& n);  // a shape node, or a placed object with a collision_preset
// The collision settings a node ends up with (its preset, or its hand-set values when "Custom").
struct NodeSettings {
  Enabled enabled = Enabled::NoCollision;
  int channel = WorldStatic;
  Responses responses = allResponses(Response::Ignore);
  bool known = true;  // false: the node names a preset that does not exist (then: no collision)
};
NodeSettings settingsOfNode(const nodes::Node& n, const Settings& settings = Settings::project());
// Copies a preset's values into the node's hand-set fields and picks "Custom" (what Unreal does when
// you switch a preset to Custom: you start from what the preset had).
void makeCustom(nodes::Node& n, const Settings& settings = Settings::project());

// The bodies of a scene: kept in step with the node tree.
class SceneCollision {
 public:
  // Adds, changes and removes bodies so they match the tree. Call every frame in play, and before
  // asking something while editing.
  void sync(const nodes::SceneTree& tree, const Settings& settings = Settings::project());
  void clear();
  World& world() { return world_; }
  const World& world() const { return world_; }
  BodyId bodyOf(nodes::NodeId node) const;
  nodes::NodeId nodeOf(BodyId body) const;

 private:
  World world_;
  std::unordered_map<nodes::NodeId, BodyId> byNode_;
};

}  // namespace devibe::collision
