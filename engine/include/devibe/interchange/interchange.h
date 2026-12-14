#pragma once
// Handing scene data to other engines and tools, piece by piece, in common formats
// that are not tied to Devibe Engine (see docs/interchange.md).
//
//   whole scene / chosen objects / one part  -> glTF 2.0 (.gltf, everything inside one file)
//   list of placed objects                   -> CSV (opens in Excel / Google Sheets / any engine)
//   tunable numbers (camera, speed, grid)    -> JSON + JSON Schema (schemas/parameters.schema.json)
//
// Every format can also be read back, so a file edited elsewhere comes home.
// Units: meters, degrees. Axes: Y up, right-handed, same as glTF, Godot and Blender's glTF export.

#include <string>
#include <vector>

#include "devibe/scene/scene_data.h"

namespace devibe::interchange {

// ---- glTF 2.0 ---------------------------------------------------------------------------

struct GltfOptions {
  bool includeGround = true;    // add the checker ground as its own node
  bool includeSettings = true;  // put camera/speed numbers in the scene's "extras"
  std::string sceneName = "DevibeScene";
};

// Returns the text of a .gltf file. Meshes, pictures (PNG) and materials are embedded,
// so the single file can be dropped into Godot, Unity (glTFast), Unreal, Blender, three.js...
// Each object node carries extras.devibe = {kind, yaw, scale, color} so nothing is lost.
std::string sceneToGltf(const scene::SceneData& scene, const GltfOptions& options = {});

// One object at the origin, for a library of parts (e.g. "cube.gltf").
std::string objectToGltf(const scene::ObjectData& object);

// Reads objects back: nodes with extras.devibe.kind become objects; position/rotation/scale
// come from the node (so moving it in another tool is kept). Other nodes are counted in *skipped.
bool sceneFromGltf(const std::string& text, scene::SceneData& out, std::string* error, int* skipped = nullptr);

// ---- CSV (one row per object) -------------------------------------------------------------

// Columns: kind,x,y,z,yaw_deg,scale_x,scale_y,scale_z,color  (color as #RRGGBBAA)
std::string objectsToCsv(const std::vector<scene::ObjectData>& objects);
bool objectsFromCsv(const std::string& text, std::vector<scene::ObjectData>& out, std::string* error,
                    int* skipped = nullptr);

// ---- Parameters (JSON) --------------------------------------------------------------------

// {"format":"devibe-parameters","version":1,"camera":{...},"player":{...},"editor":{...}}
std::string settingsToJson(const scene::SceneSettings& settings);
bool settingsFromJson(const std::string& text, scene::SceneSettings& out, std::string* error);

// ---- helpers ------------------------------------------------------------------------------

std::string colorToHex(const glm::vec4& color);              // "#RRGGBBAA"
bool colorFromHex(const std::string& text, glm::vec4& out);  // "#RGB", "#RRGGBB" or "#RRGGBBAA"

// Writes through a temporary file, so a crash never leaves half a file. Path is UTF-8.
bool writeTextFile(const std::string& path, const std::string& text, std::string* error);
bool readTextFile(const std::string& path, std::string& out, std::string* error);

}  // namespace devibe::interchange
