// Materials by file: loading "*.material.json", having the renderer make them, and the
// "material" property that gives one to a node.

#include <cstdio>
#include <vector>

#include "devibe/core/image_io.h"
#include "devibe/material/material.h"
#include "devibe/scene/node_world.h"

namespace devibe::material {

namespace fs = std::filesystem;

void registerModule() {
  nodes::ClassDB& db = nodes::ClassDB::instance();
  if (db.property("CanvasItem", "material")) return;
  scene::registerWorldNodeClasses();  // (MeshInstance3D must be there before it gets a property)
  nodes::PropertyInfo p = nodes::fileProp("material", kFileExtension, "マテリアル", "見た目");
  p.noteJa = "マテリアルエディターで作った材質のファイル（materials フォルダーの *.material.json）。空なら、いつもの見た目";
  // 3D shapes: lit physically by the scene's lights
  db.addProperty("MeshInstance3D", p);
  // every 2D and UI node: drawn by the same graph, without lights
  p.group = "表示";
  db.addProperty("CanvasItem", p);
}

Library::~Library() { clear(); }

void Library::setProjectDir(const fs::path& dir) {
  if (dir == dir_) return;
  clear();
  dir_ = dir;
}

void Library::clear() {
  for (auto& [path, e] : entries_)
    if (e.handle.valid()) renderer_.destroyMaterial(e.handle);
  entries_.clear();
  textures_.clear();  // (the renderer keeps textures until it ends; they are small in number)
}

fs::path Library::resolve(const std::string& path) const {
  const fs::path p{std::u8string(path.begin(), path.end())};
  return p.is_absolute() || dir_.empty() ? p : dir_ / p;
}

render::TextureHandle Library::texture(const std::string& file) {
  if (auto it = textures_.find(file); it != textures_.end()) return it->second;
  std::string name = file;
  bool pixel = false;
  if (const std::size_t mark = name.rfind("#pixel"); mark != std::string::npos && mark + 6 == name.size()) {
    name.resize(mark);
    pixel = true;
  }
  render::TextureHandle handle;
  int w = 0, h = 0;
  std::vector<std::uint8_t> rgba;
  const fs::path full = resolve(name);
  const std::u8string u8 = full.u8string();
  if (loadImage(std::string(u8.begin(), u8.end()), w, h, rgba) && w > 0 && h > 0) {
    render::TextureDesc d;
    d.width = w;
    d.height = h;
    d.rgba = rgba.data();
    d.repeat = true;
    d.pixelated = pixel;
    handle = renderer_.createTexture(d);
  } else {
    std::fprintf(stderr, "[Material] picture not found: %s\n", name.c_str());
  }
  textures_[file] = handle;  // failures are remembered too (drawn as white)
  return handle;
}

bool Library::build(Entry& e, const Graph& graph, std::string* error) {
  const Compiled c = compile(graph);
  if (!c.ok) {
    std::string text;
    for (const Issue& i : c.issues)
      if (i.error) text += (text.empty() ? "" : " / ") + i.textJa;
    if (error) *error = text;
    return false;
  }
  std::vector<render::TextureHandle> textures;
  for (const std::string& file : c.program.textures) textures.push_back(texture(file));
  std::string why;
  if (e.handle.valid()) {
    if (!renderer_.updateMaterial(e.handle, c.program, textures, &why)) {
      if (error) *error = why;
      return false;
    }
  } else {
    e.handle = renderer_.createMaterial(c.program, textures, &why);
    if (!e.handle.valid()) {
      if (error) *error = why;
      return false;
    }
  }
  return true;
}

render::MaterialHandle Library::handle(const std::string& path) {
  if (path.empty()) return {};
  if (auto it = entries_.find(path); it != entries_.end()) return it->second.handle;
  Entry e;
  const fs::path file = resolve(path);
  std::error_code ec;
  e.written = fs::last_write_time(file, ec);
  Graph g;
  std::string error;
  if (ec) {
    e.error = "ファイルがありません";
  } else if (!loadFile(file, g, &error)) {
    e.error = error;
  } else if (!build(e, g, &error)) {
    e.error = error;
  }
  if (!e.error.empty()) std::fprintf(stderr, "[Material] %s: %s\n", path.c_str(), e.error.c_str());
  entries_[path] = e;
  return e.handle;
}

std::string Library::errorOf(const std::string& path) const {
  auto it = entries_.find(path);
  return it == entries_.end() ? std::string{} : it->second.error;
}

bool Library::show(const std::string& path, const Graph& graph, std::string* error) {
  if (path.empty()) return false;
  Entry& e = entries_[path];
  std::string why;
  if (!build(e, graph, &why)) {
    if (error) *error = why;
    return false;
  }
  e.error.clear();
  e.shown = true;
  return true;
}

void Library::refresh() {
  std::vector<std::string> changed;
  for (auto& [path, e] : entries_) {
    if (e.shown) continue;  // the editor decides what is shown
    std::error_code ec;
    const auto written = fs::last_write_time(resolve(path), ec);
    if (ec) continue;
    if (written != e.written) changed.push_back(path);
  }
  for (const std::string& path : changed) {
    Entry& e = entries_[path];
    std::error_code ec;
    e.written = fs::last_write_time(resolve(path), ec);
    Graph g;
    std::string error;
    if (!loadFile(resolve(path), g, &error) || !build(e, g, &error)) e.error = error;
    else e.error.clear();
    if (!e.error.empty()) std::fprintf(stderr, "[Material] %s: %s\n", path.c_str(), e.error.c_str());
  }
}

void Library::forget(const std::string& path) {
  auto it = entries_.find(path);
  if (it == entries_.end()) return;
  // The handle stays (things drawn with it keep working); the file is read again right away.
  Entry& e = it->second;
  e.shown = false;
  std::error_code ec;
  e.written = fs::last_write_time(resolve(path), ec);
  Graph g;
  std::string error;
  if (ec) e.error = "ファイルがありません";
  else if (!loadFile(resolve(path), g, &error) || !build(e, g, &error)) e.error = error;
  else e.error.clear();
}

}  // namespace devibe::material
