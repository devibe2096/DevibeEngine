#pragma once
// Plain description of a scene: what is placed where, plus tunable numbers.
// This is what gets saved to / loaded from a .scene.json file, and what undo/redo stores.

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/scene/lights.h"
#include "devibe/scene/post_volume.h"
#include "devibe/scene/prefabs.h"

namespace devibe::scene {

struct ObjectData {
  PrefabKind kind = PrefabKind::Cube;
  glm::vec3 position{0.0f};
  float yawDeg = 0.0f;
  glm::vec3 scale{1.0f};
  glm::vec4 color{1.0f};
  PostVolume volume;  // only used by PrefabKind::PostVolume
  Light light;        // only used by the light kinds
  // Shapes only: a material file made in the material editor (inside the project). Empty: the
  // prototype look. It lives on the node (property "material"); the object list does not save it.
  std::string material;

  bool operator==(const ObjectData&) const = default;
};

ObjectData makeDefaultObject(PrefabKind kind, glm::vec3 position = glm::vec3{0.0f});

// A post process volume's numbers as JSON text and back (kept with its node in the node tree).
std::string volumeToJsonText(const PostVolume& v);
bool volumeFromJsonText(const std::string& text, PostVolume& v);
// One setting of a volume by its place in that JSON ("bloom.intensity", "lens.tonemapper",
// "light.sunColor" with three numbers ...). False and *error (Japanese, for people) when there is
// no such setting or the value does not fit. Used by the console.
bool setVolumeValue(PostVolume& v, const std::string& key, const std::vector<std::string>& values, std::string* error = nullptr);

struct SceneSettings {
  // camera
  float cameraYawDeg = 45.0f;
  float cameraPitchDeg = 50.0f;
  float cameraDistance = 11.0f;
  float cameraFovDeg = 40.0f;
  bool cameraOrthographic = false;
  float cameraOrthoHeight = 12.0f;
  float followSharpness = 8.0f;
  // player
  float playerSpeed = 5.0f;
  float playerRunMultiplier = 1.8f;
  // editor
  bool gridSnap = true;
  float gridSize = 0.5f;

  bool operator==(const SceneSettings&) const = default;
};

struct SceneData {
  SceneSettings settings;
  std::vector<ObjectData> objects;
  // The node tree (devibe/nodes, JSON text). Empty in files from before the node tree:
  // then the editor makes the tree from `objects`. `objects` is still written (other tools read it).
  std::string nodes;
};

inline constexpr int kSceneFormatVersion = 1;

std::string sceneToJson(const SceneData& scene);

// Returns false and fills *error (Japanese, for people) when the text is not a valid scene.
// Unknown object kinds are skipped and counted in *skipped.
bool sceneFromJson(const std::string& text, SceneData& out, std::string* error, int* skipped = nullptr);

bool saveSceneFile(const std::string& path, const SceneData& scene, std::string* error);
bool loadSceneFile(const std::string& path, SceneData& out, std::string* error, int* skipped = nullptr);

// Undo / redo history of the placed objects.
class EditHistory {
 public:
  void reset(std::vector<ObjectData> current);
  // Call after every finished edit with the new state.
  void commit(std::vector<ObjectData> current);
  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }
  const std::vector<ObjectData>& undo();  // returns the state to show now
  const std::vector<ObjectData>& redo();
  const std::vector<ObjectData>& current() const { return current_; }

 private:
  static constexpr std::size_t kMaxSteps = 200;
  std::vector<ObjectData> current_;
  std::vector<std::vector<ObjectData>> undo_;
  std::vector<std::vector<ObjectData>> redo_;
};

}  // namespace devibe::scene
