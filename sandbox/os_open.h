#pragma once
#include <filesystem>

namespace devibe::app {

// Opens a file with its usual app, or a folder in the file manager (Explorer / Finder / ...).
bool openWithSystem(const std::filesystem::path& path);

// When the program has nowhere to print (started by double-click, no console and no pipe),
// sends printf / error output to this file instead. Returns true if it did.
bool sendOutputToLogFileIfNoConsole(const std::filesystem::path& logFile);

}  // namespace devibe::app
