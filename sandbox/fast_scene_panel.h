#pragma once
// Fast Scene panel (after the Godot add-on of the same idea): a hand-made list of scenes with
// pictures, to jump to a level at once. Add Scene / Add Current Scene, groups, Run / Edit,
// check marks, reorder (buttons or drag), duplicate, delete, and the path of the chosen scene.
// The list is kept in <project>/.devibe/fast_scenes.json, the pictures in .devibe/cache/thumbnails/.

#include <filesystem>
#include <map>
#include <string>

#include "devibe/project/editor_panels.h"
#include "devibe/render/renderer.h"

namespace devibe::app {

class Editor;

class FastScenePanel {
 public:
  static constexpr int kThumbW = 192, kThumbH = 108;
  static constexpr const char* kWindowId = "###fastscene";

  FastScenePanel(Editor& editor, render::Renderer& renderer);

  void load();  // the list of the editor's project
  bool save();
  void draw(bool ja, bool* open);

  // The editor saved a new picture for this scene: show it.
  void thumbnailChanged(const std::string& relative);

  // --- the button actions (also used by the self test) ---
  project::FastSceneList& list() { return list_; }
  bool addScene(const std::string& relative);
  bool addCurrentScene();  // the open scene; asks for a name first when it was never saved
  bool duplicate(int index);
  bool move(int index, int delta);  // -1 up, +1 down (among the scenes the group drop-down shows)
  void runScene(int index);
  void editScene(int index);
  void removeScene(int index);
  void setGroupFilter(const std::string& group) { filter_ = Filter::Group; filterGroup_ = group; }
  void showAllGroups() { filter_ = Filter::All; }
  int selected() const { return selected_; }
  void select(int index) { selected_ = index; }
  bool hasThumbnail(const std::string& relative) const;

 private:
  enum class Filter { All, Group };
  bool shown(const project::FastScene& s) const { return filter_ == Filter::All || s.group == filterGroup_; }
  std::string newSceneGroup() const { return filter_ == Filter::Group ? filterGroup_ : std::string(); }
  render::TextureHandle thumbnail(const std::string& relative);
  void drawHeader(bool ja);
  void drawRow(bool ja, int index, float width);
  void drawFooter(bool ja);
  void drawPopups(bool ja);
  void changed();

  Editor& editor_;
  render::Renderer& renderer_;
  project::FastSceneList list_;
  std::filesystem::path file_;
  Filter filter_ = Filter::All;
  std::string filterGroup_;
  int selected_ = -1;
  std::string message_;
  float messageAge_ = 0.0f;
  bool openAddPopup_ = false, openGroupPopup_ = false;
  char groupName_[64] = {};

  struct Thumb {
    render::TextureHandle texture;
    bool tried = false;  // looked for the file already (missing pictures are not looked for every frame)
  };
  std::map<std::string, Thumb> thumbs_;
};

}  // namespace devibe::app
