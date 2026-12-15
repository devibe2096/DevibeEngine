#pragma once
// Module "material": materials made of nodes, after Unreal's Material Editor.
//
//   Graph     the nodes and the wires between their pins, as the material editor shows them.
//             One node is the output (base color, metallic, specular, roughness, emissive,
//             opacity - the pins of Unreal's main material node).
//   compile   turns a graph into a render::MaterialProgram (devibe/render/material_ir.h): a list
//             of simple steps the renderer makes a shader from. Numbers widen to vectors the
//             way they do in Unreal (a number times a color is a color); what does not fit is
//             reported per node.
//   files     a material is a "*.material.json" file in the project (folder "materials").
//   Library   loads the files, has the renderer make them, and hands out handles by path.
//
// Things are given a material by their "material" property: 3D shapes (MeshInstance3D) are then
// lit physically (GGX); 2D and UI nodes (every CanvasItem) are drawn by the same graph without
// lights. Turn the module off with -DDEVIBE_MODULE_MATERIAL=OFF.

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/nodes/node.h"
#include "devibe/render/material_ir.h"
#include "devibe/render/renderer.h"

namespace devibe::material {

void registerModule();  // safe to call more than once

inline constexpr const char* kFileExtension = ".material.json";

// ---------------------------------------------------------------- what nodes there are

enum class PinKind : std::uint8_t { Float, Vec2, Vec3, Vec4, Any };  // Any: a number or a vector (math)

struct InputDef {
  std::string id;  // "a", "uv", "alpha"
  std::string labelJa, labelEn;
  PinKind kind = PinKind::Any;
  glm::vec4 fallback{0.0f};  // the value while nothing is connected (shown on the node, can be changed)
  // false: an unconnected pin means "the usual thing" (a picture's UV: the mesh's UV) and shows no value
  bool editable = true;
};

struct OutputDef {
  std::string id;  // "out", "rgb", "a"
  std::string labelJa, labelEn;
  PinKind kind = PinKind::Any;
};

enum class FieldKind : std::uint8_t { Float, Vec2, Vec3, Color3, Color4, Bool, Choice, Text, File };

// A value set on the node itself (a constant's number, a picture's file, a parameter's name).
struct FieldDef {
  std::string id;
  std::string labelJa, labelEn;
  FieldKind kind = FieldKind::Float;
  glm::vec4 value{0.0f};  // the default (Bool / Choice: x)
  std::string text;       // Text / File: the default
  std::vector<std::string> choicesJa, choicesEn;
  float min = 0.0f, max = 0.0f, step = 0.01f;
};

struct NodeType {
  std::string id;        // "Multiply"
  std::string labelJa, labelEn;
  std::string category;  // "output" "constant" "parameter" "input" "texture" "math" "vector" "pattern"
  std::string noteJa;    // what it does, for the tooltip
  std::vector<InputDef> inputs;
  std::vector<OutputDef> outputs;
  std::vector<FieldDef> fields;
};

const std::vector<NodeType>& nodeTypes();
const NodeType* findNodeType(const std::string& id);
struct CategoryInfo {
  const char* id;
  const char* labelJa;
  const char* labelEn;
};
const std::vector<CategoryInfo>& categories();  // in the order menus show them

// ---------------------------------------------------------------- a graph

struct GraphNode {
  int id = 0;
  std::string type;
  glm::vec2 position{0.0f};                 // on the editor's canvas
  std::map<std::string, glm::vec4> values;  // input fallbacks and number fields that differ from the default
  std::map<std::string, std::string> texts; // text and file fields
  bool operator==(const GraphNode&) const = default;
};

struct Link {
  int fromNode = 0;
  std::string fromPin;  // an output
  int toNode = 0;
  std::string toPin;    // an input (an input takes one wire)
  bool operator==(const Link&) const = default;
};

struct Graph {
  std::vector<GraphNode> nodes;
  std::vector<Link> links;

  GraphNode* find(int id);
  const GraphNode* find(int id) const;
  const GraphNode* output() const;  // the "Output" node
  // Adds a node (its id is new). Position on the canvas.
  GraphNode& add(const std::string& type, glm::vec2 position = glm::vec2{0.0f});
  // Removes a node and its wires. The output node stays.
  bool remove(int id);
  // Connects an output to an input (what was on that input goes). False: no such pins, or it would be a loop.
  bool connect(int fromNode, const std::string& fromPin, int toNode, const std::string& toPin);
  bool disconnect(int toNode, const std::string& toPin);
  const Link* linkTo(int toNode, const std::string& toPin) const;
  // A field's or an unconnected input's value (the stored one, else the type's default).
  glm::vec4 value(const GraphNode& node, const std::string& id) const;
  std::string text(const GraphNode& node, const std::string& id) const;
  bool operator==(const Graph&) const = default;
};

Graph emptyGraph();  // only the output node

std::string toJson(const Graph& graph);
bool fromJson(const std::string& text, Graph& out, std::string* error = nullptr);
bool loadFile(const std::filesystem::path& file, Graph& out, std::string* error = nullptr);
bool saveFile(const std::filesystem::path& file, const Graph& graph, std::string* error = nullptr);

// ---------------------------------------------------------------- ready-made materials

enum class Template : std::uint8_t { Basic, Metal, Plastic, Glow, Checker, Rock, Water, Hologram, Dissolve, SpriteFlash, Count };
const char* templateName(Template t);     // "Metal"
const char* templateLabelJa(Template t);  // "金属"
Template templateFromName(const std::string& name);  // Count when there is none
Graph makeTemplate(Template t);

// ---------------------------------------------------------------- graph -> program

struct Issue {
  int node = 0;  // which node (0: the graph as a whole)
  std::string textJa;
  bool error = true;  // false: a hint, the material still works
};

struct Compiled {
  render::MaterialProgram program;
  std::vector<Issue> issues;
  bool ok = false;  // no errors: the program can be used
  // The kind each output pin turned out to have (key: outputKey(node, pin)); only pins that are used.
  std::map<std::string, render::MatType> pinTypes;
  // The step that gives each used output pin's value (same key), for looking at a pin's value.
  std::map<std::string, int> pinSteps;
};
std::string outputKey(int node, const std::string& pin);
Compiled compile(const Graph& graph);

// ---------------------------------------------------------------- materials by file

// Loads material files of a project and keeps what the renderer made of them.
class Library {
 public:
  explicit Library(render::Renderer& renderer) : renderer_(renderer) {}
  ~Library();
  void setProjectDir(const std::filesystem::path& dir);
  const std::filesystem::path& projectDir() const { return dir_; }

  // The material of a file (a path inside the project, "materials/gold.material.json"). It is
  // loaded the first time it is asked for. An invalid handle when the file is missing or broken.
  render::MaterialHandle handle(const std::string& path);
  // What is wrong with the file's material (empty: nothing).
  std::string errorOf(const std::string& path) const;
  // Shows a graph in place of the file's saved one, for everything that uses the file (the
  // material editor while its graph is being changed). False: it does not compile; what was shown stays.
  bool show(const std::string& path, const Graph& graph, std::string* error = nullptr);
  // Looks at the files again: those that changed on disk are loaded again (call now and then).
  void refresh();
  void forget(const std::string& path);  // loaded from the file again the next time
  void clear();

  // A picture file as a texture (kept; the same file is loaded once). "#pixel" at the end of the
  // path: sharp pixels instead of smooth.
  render::TextureHandle texture(const std::string& file);

 private:
  struct Entry {
    render::MaterialHandle handle;
    std::filesystem::file_time_type written{};
    std::string error;
    bool shown = false;  // a graph from the editor is shown, not the file
  };
  bool build(Entry& e, const Graph& graph, std::string* error);
  std::filesystem::path resolve(const std::string& path) const;
  render::Renderer& renderer_;
  std::filesystem::path dir_;
  std::map<std::string, Entry> entries_;
  std::map<std::string, render::TextureHandle> textures_;
};

}  // namespace devibe::material
