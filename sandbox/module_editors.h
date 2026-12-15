#pragma once
// Editor screens that belong to optional modules. Each module has its own file
// (sandbox/<module>_editor.cpp) whose body is inside `#if DEVIBE_MODULE_<NAME>`; the rest of the
// editor reaches them only through modules.h (docs/modules.md).

#include <string>
#include <vector>

#include "devibe/nodes/node.h"
#include "modules.h"

#if DEVIBE_MODULE_SEQUENCER
#include "devibe/sequencer/sequencer.h"
#endif
#if DEVIBE_MODULE_MATERIAL
#include "devibe/material/material.h"
#endif

namespace sandbox_modules::detail {

#if DEVIBE_MODULE_COLLISION
// The answers per channel under a node's properties (Unreal: Details > Collision). True = an edit finished.
bool collisionInspector(devibe::nodes::Node& node, bool ja);
// Project settings > Collision: channels and presets, saved to <project>/collision.json.
void collisionSettings(bool* open, bool ja, const std::string& projectDir);
#endif

#if DEVIBE_MODULE_PARTICLES
// For a particle system or emitter: play again from the start, and how many particles are alive.
bool particlesInspector(devibe::nodes::Node& node, const devibe::nodes::SceneTree& tree, bool ja);
#endif

#if DEVIBE_MODULE_SEQUENCER
// The timeline's state (one per editor): which sequence it shows, where the playhead is, and
// whether the scene shows that moment. The panel, the console and the editor's hooks share it.
struct SequencerEdit {
  devibe::sequencer::Preview preview;
  devibe::nodes::NodeId sequence = devibe::nodes::kNoNode;  // the sequence in the timeline
  float time = 0.0f;           // the playhead, seconds
  bool showing = false;        // the scene shows the moment under the playhead
  bool playing = false;        // the playhead runs
  bool loop = false;           // ... and starts again at the end
  bool autoKey = false;        // a tracked value the user changes becomes a key
  bool throughCamera = false;  // the 3D view looks through the sequence's camera cuts
  bool refresh = false;        // the data changed: show the moment again
  devibe::nodes::NodeId pilot = devibe::nodes::kNoNode;  // a camera the 3D view is locked to ("look through this camera")

  // The sequence node, or nullptr when it is gone.
  devibe::nodes::Node* node(const devibe::nodes::SceneTree& tree) const;
  // The node's sequence (read again only when the node's data changed).
  const devibe::sequencer::SequenceData& data(const devibe::nodes::Node& sequence);
  // Puts the playhead somewhere in a sequence and shows that moment in the scene.
  void scrub(devibe::nodes::NodeId sequence, float seconds);
  // Stops showing: the scene is as placed again. True when node values moved.
  bool hide(devibe::nodes::SceneTree& tree);

 private:
  std::string dataFrom_;
  devibe::nodes::NodeId dataOf_ = devibe::nodes::kNoNode;
  devibe::sequencer::SequenceData data_;
};
SequencerEdit& sequencerEdit();

// The timeline: tracks and keys, camera cuts, triggers, the fade; scrubbing and playing.
void sequencerPanel(EditorHost& host, bool* open);
// Under a Sequence's or a camera's properties: open the timeline, copy the view to the camera ...
bool sequencerInspector(devibe::nodes::Node& node, EditorHost& host);
// The console's "seq ..." commands.
ConsoleResult sequencerConsole(devibe::nodes::SceneTree& tree, const std::vector<std::string>& a, bool play, const ViewPose& view);
// Sets a node off like a trigger of a sequence does (in modules.cpp: it knows the other modules).
bool setOff(devibe::nodes::SceneTree& tree, devibe::nodes::Node& target, bool play);
#endif

#if DEVIBE_MODULE_MATERIAL
// What the material screens share (made by materialsInit in modules.cpp).
struct MaterialContext {
  devibe::render::Renderer* renderer = nullptr;
  devibe::material::Library* library = nullptr;
  PreviewMeshes meshes;
  float time = 0.0f;  // seconds, for materials that move
};
MaterialContext& materialContext();
// The material editor window: the node graph, the preview, the selected node's values.
void materialEditorWindow(EditorHost& host, bool* open);
void materialEditorShow(const std::string& path);  // put this file into the editor
bool materialEditorTakeWanted();
// Under the properties of a node that can have a material: make a new one, edit it.
bool materialInspector(devibe::nodes::Node& node, EditorHost& host);
// Saves the graph the editor shows / makes it from a template, for the console.
ConsoleResult materialConsole(devibe::nodes::SceneTree& tree, const std::vector<std::string>& a);
std::string materialSelfCheck();
std::string materialCreateFile(const std::string& templateId, const std::string& name, std::string* error);
#endif

}  // namespace sandbox_modules::detail
