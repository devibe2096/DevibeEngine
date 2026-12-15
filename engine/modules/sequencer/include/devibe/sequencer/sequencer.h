#pragma once
// Module "sequencer": cutscenes on a timeline, after Unreal's Sequencer.
//
//   Sequence   a node holding one cutscene: tracks with keys, camera cuts, triggers and a fade.
//              (Unreal: a Level Sequence and its player in one.) Its data is saved with the node.
//   Camera3D   a camera placed in the scene (Unreal: a Cine Camera Actor). Camera cuts choose
//              which camera shows the picture, with an optional glide from the one before.
//              In a 2D scene the cuts choose among the 2d module's Camera2D nodes the same way.
//
//   track      one property of one node over time (position, rotation, scale, color, a light's
//              brightness, a UI value ...). Works on 3D, 2D and UI nodes alike.
//   key        a value at a time. From a key to the next the value steps (Constant), goes
//              straight (Linear) or eases smoothly through the keys (Cubic).
//   camera cut from this time on, the picture comes from this camera
//   trigger    at this time, set a node off: a sound plays, a particle system starts again,
//              a tween / timer / another sequence starts
//   fade       how black the picture is (0 clear .. 1 black) over time
//
// In play, Player::step runs the sequences. While editing, Preview shows any moment of one
// (scrubbing) and takes it away again before the scene is saved, so the saved scene is always the
// scene as it was placed. Turn the module off with -DDEVIBE_MODULE_SEQUENCER=OFF.

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/nodes/node.h"

namespace devibe::sequencer {

void registerModule();  // safe to call more than once

bool isSequence(const nodes::Node& n);
bool isCamera3D(const nodes::Node& n);
bool isCamera2D(const nodes::Node& n);
inline bool isCamera(const nodes::Node& n) { return isCamera3D(n) || isCamera2D(n); }

// ---------------------------------------------------------------- data

enum class Interp : std::uint8_t { Constant, Linear, Cubic };
const char* interpName(Interp i);  // "constant" / "linear" / "cubic"

struct Key {
  float time = 0.0f;              // seconds from the start
  glm::vec4 value{0.0f};          // as many numbers as the property has (a switch is 0 or 1)
  Interp interp = Interp::Cubic;  // how the value goes from this key to the next
  bool operator==(const Key&) const = default;
};

struct Track {
  std::string target;     // the node: its path from the scene's root ("Scene/Door")
  std::string property;   // "position", "rotation_degrees", "modulate", "light_energy" ...
  std::vector<Key> keys;  // in time order
  bool enabled = true;
  bool operator==(const Track&) const = default;
};

struct CameraCut {
  float time = 0.0f;
  std::string camera;  // path of a camera node. Empty: back to the game's own camera
  float blend = 0.0f;  // seconds of gliding from the camera before (0 = a hard cut)
  bool operator==(const CameraCut&) const = default;
};

struct Trigger {
  float time = 0.0f;
  std::string target;  // path of the node to set off
  bool operator==(const Trigger&) const = default;
};

struct SequenceData {
  std::vector<Track> tracks;
  std::vector<CameraCut> cuts;    // in time order
  std::vector<Trigger> triggers;  // in time order
  std::vector<Key> fade;          // value.x: 0 clear .. 1 black
  bool empty() const { return tracks.empty() && cuts.empty() && triggers.empty() && fade.empty(); }
  bool operator==(const SequenceData&) const = default;
};

std::string toJson(const SequenceData& data);
bool fromJson(const std::string& text, SequenceData& out, std::string* error = nullptr);
// The data of a Sequence node (kept in the node's payload, so it is saved and undone with it).
SequenceData dataOf(const nodes::Node& sequence);
void setData(nodes::Node& sequence, const SequenceData& data);

// ---------------------------------------------------------------- keys and values

// The value of a list of keys at a time (before the first key: the first; after the last: the last).
glm::vec4 evaluate(const std::vector<Key>& keys, float time);
// The same without going between keys: the value of the key at or before the time (switches).
glm::vec4 evaluateStepped(const std::vector<Key>& keys, float time);
// Adds a key, or replaces the one at the same time (within half a millisecond). Returns its index.
int setKey(std::vector<Key>& keys, float time, glm::vec4 value, Interp interp = Interp::Cubic);
// The index of the key at this time (within `tolerance` seconds), -1 when there is none.
int keyAt(const std::vector<Key>& keys, float time, float tolerance = 0.0005f);
Track* findTrack(SequenceData& data, const std::string& target, const std::string& property);
const Track* findTrack(const SequenceData& data, const std::string& target, const std::string& property);
Track& addTrack(SequenceData& data, const std::string& target, const std::string& property);  // or the one already there
void sortByTime(SequenceData& data);
// The time of the last key / cut / trigger (0 when empty): how long the sequence needs to be.
float lastTime(const SequenceData& data);
// A node was renamed or moved: paths that start with `from` now start with `to`. True when something changed.
bool retarget(SequenceData& data, const std::string& from, const std::string& to);
// The same for every Sequence node of a tree (their tracks, cuts, triggers and "play_on_overlap").
int retargetAll(nodes::SceneTree& tree, const std::string& from, const std::string& to);

bool canAnimate(nodes::ValueType type);  // numbers, vectors, colors and switches (not text)
int numberCount(nodes::ValueType type);  // 1..4
glm::vec4 numbersOf(const nodes::Value& value);
nodes::Value valueFrom(glm::vec4 numbers, nodes::ValueType type);
// True when the node's class has the property (or the node carries a value for it).
bool hasProperty(const nodes::Node& node, const std::string& property);
nodes::ValueType propertyType(const nodes::Node& node, const std::string& property);
// The properties of a node that a track can move, in the order the inspector shows them.
std::vector<std::string> animatableProperties(const nodes::Node& node);

// ---------------------------------------------------------------- showing a moment

// Sets every tracked property to its value at `time`. Nodes that changed are added to `changed`.
void apply(const SequenceData& data, nodes::SceneTree& tree, float time, std::vector<nodes::NodeId>* changed = nullptr);

struct CameraState {
  nodes::NodeId camera = nodes::kNoNode;    // the camera that shows the picture (kNoNode: the game's own)
  nodes::NodeId previous = nodes::kNoNode;  // the one before, while gliding (kNoNode: the game's own)
  float blend = 1.0f;                       // 0 = still the previous one .. 1 = fully the new one (eased)
  bool active = false;                      // false: no camera cut has happened yet at this time
};
CameraState cameraAt(const SequenceData& data, const nodes::SceneTree& tree, float time);
float fadeAt(const SequenceData& data, float time);

// A 3D camera's place and view. forward is where it looks (a Node3D looks along its -Z).
struct CameraPose {
  glm::vec3 position{0.0f};
  glm::vec3 forward{0.0f, 0.0f, -1.0f};
  float fovDegrees = 50.0f;
  float focusDistance = 10.0f;  // how far away the thing it looks at is (depth of field, sound)
};
CameraPose poseOf(const nodes::Node& camera3D);
CameraPose mixPoses(const CameraPose& a, const CameraPose& b, float t);
// The rotation_degrees a Camera3D needs to look along `forward` (no roll).
glm::vec3 rotationLookingAlong(glm::vec3 forward);
// Puts a Camera3D where the pose is (its world place, looking the same way, same angle of view).
void setPose(nodes::Node& camera3D, const CameraPose& pose);

// A 2D camera: the canvas point in the middle of the screen, and the zoom.
struct CameraPose2D {
  glm::vec2 position{0.0f};
  glm::vec2 zoom{1.0f};
};
CameraPose2D pose2DOf(const nodes::Node& camera2D);
CameraPose2D mixPoses(const CameraPose2D& a, const CameraPose2D& b, float t);
glm::mat3 canvasTransform(const CameraPose2D& pose, glm::vec2 viewport);  // canvas -> screen
// The first Camera3D with "current" on that is shown (kNoNode: none).
nodes::NodeId currentCamera3D(const nodes::SceneTree& tree);

// ---------------------------------------------------------------- playing (in the game)

struct PlayerEvent {
  enum class Kind : std::uint8_t { Started, Trigger, Finished } kind = Kind::Trigger;
  nodes::NodeId sequence = nodes::kNoNode;
  std::string sequenceName;
  nodes::NodeId target = nodes::kNoNode;  // Trigger: the node to set off (kNoNode: not found)
  std::string targetPath;
};
std::string eventText(const PlayerEvent& e);  // "Intro: trigger Scene/Fx"

class Player {
 public:
  // Play begins: sequences with autoplay start.
  void start(nodes::SceneTree& tree);
  // Moves every playing sequence on by dt and applies it. Returns what happened since the last step.
  std::vector<PlayerEvent> step(nodes::SceneTree& tree, float dt);
  const std::vector<nodes::NodeId>& changed() const { return changed_; }
  bool play(nodes::SceneTree& tree, nodes::NodeId sequence, float fromTime = 0.0f);
  void stop(nodes::SceneTree& tree, nodes::NodeId sequence);  // puts things back when "restore_state" is on
  void clear();                                               // forget everything (play ends)
  bool playing(nodes::NodeId sequence) const { return playing_.count(sequence) != 0; }
  float time(nodes::NodeId sequence) const;  // -1 when not playing
  bool anyPlaying() const { return !playing_.empty(); }
  // Two shapes began to overlap: sequences whose "play_on_overlap" names one of the two start.
  // Returns how many started.
  int overlapBegan(nodes::SceneTree& tree, nodes::NodeId a, nodes::NodeId b);

  // What the playing sequences ask of the picture.
  CameraState camera(const nodes::SceneTree& tree) const;  // the sequence started last that has cuts
  float fade() const;                                      // the blackest one
  bool blocksInput(const nodes::SceneTree& tree) const;

 private:
  struct State {
    float time = 0.0f;
    bool fresh = true;        // not stepped yet: the first step shows the start time itself
    std::uint64_t order = 0;  // which started later
    std::string payloadSeen;  // the data below was read from this text
    SequenceData data;
    std::map<std::pair<nodes::NodeId, std::string>, nodes::Value> before;  // values to put back (restore_state)
  };
  static void refresh(State& s, const nodes::Node& sequence);
  void putBack(nodes::SceneTree& tree, const State& s);
  std::map<nodes::NodeId, State> playing_;
  std::vector<PlayerEvent> pending_;
  std::vector<nodes::NodeId> changed_;
  std::uint64_t counter_ = 0;
};

// ---------------------------------------------------------------- looking at a moment (in the editor)

// Shows one moment of one sequence in the scene while editing. It remembers the values of
// everything the sequence moves ("as placed") and can put them back at any time:
//
//   show(tree, sequence, time)   the scene shows that moment
//   suspend(tree)                everything is back as placed (before saving / an undo step)
//   resume(tree)                 the moment is shown again
//   stop(tree)                   the preview ends, everything is back as placed
//
// A change the user makes to a tracked property while a moment is shown stays through
// suspend() / resume(), so it can still be made a key (keyChanges(), or a key button); the next
// show() loses it. With Unreal's "auto key", keyChanges() is called right after every change.
class Preview {
 public:
  bool active() const { return sequence_ != nodes::kNoNode; }
  bool suspended() const { return suspended_; }
  nodes::NodeId sequence() const { return sequence_; }
  float time() const { return time_; }

  void show(nodes::SceneTree& tree, nodes::NodeId sequence, float time);
  void suspend(nodes::SceneTree& tree);
  void resume(nodes::SceneTree& tree);
  void stop(nodes::SceneTree& tree);
  // The tree was replaced by an older or newer state of itself (undo, redo): what it holds now is
  // "as placed". The preview stays on; call resume() to show the moment again.
  void treeReplaced();
  // Tracked properties whose value no longer is what was shown (the user moved them) get a key at
  // the shown time. Returns how many; the sequence node is updated. setKeys false: only counts.
  int keyChanges(nodes::SceneTree& tree, bool setKeys = true);
  // Nodes whose values moved in the last show / suspend / resume / stop.
  const std::vector<nodes::NodeId>& changed() const { return changed_; }

 private:
  using Slot = std::pair<nodes::NodeId, std::string>;  // a node and one of its properties
  void putBack(nodes::SceneTree& tree);
  nodes::NodeId sequence_ = nodes::kNoNode;
  float time_ = 0.0f;
  bool suspended_ = false;
  std::map<Slot, nodes::Value> placed_;  // the values as placed
  std::map<Slot, nodes::Value> shown_;   // the values of the shown moment, as the nodes took them
  std::map<Slot, nodes::Value> held_;    // between suspend() and resume(): what the user had changed
  std::vector<nodes::NodeId> changed_;
};

}  // namespace devibe::sequencer
