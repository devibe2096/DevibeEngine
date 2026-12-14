#pragma once
// The first screen, like Unreal's Project Browser / Godot's Project Manager:
// recently opened projects, make a new one, or open a folder.

#include <filesystem>
#include <optional>
#include <string>

#include "devibe/project/project.h"

namespace devibe::app {

class ProjectBrowser {
 public:
  ProjectBrowser(project::RecentProjects& recent, std::filesystem::path engineRoot);
  // Draws the screen (fills the window). Returns the project to open once one is chosen.
  std::optional<project::Project> draw(bool ja);

 private:
  project::RecentProjects& recent_;
  std::filesystem::path engineRoot_;
  std::string newName_ = "MyGame";
  std::string newParent_;
  std::string message_;
  std::optional<project::Project> open(const std::filesystem::path& dir);
};

}  // namespace devibe::app
