#pragma once
#include <filesystem>

namespace devibe::app {

// Opens a file with its usual app, or a folder in the file manager (Explorer / Finder / ...).
bool openWithSystem(const std::filesystem::path& path);

}  // namespace devibe::app
