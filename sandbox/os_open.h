#pragma once
#include <filesystem>
#include <string>

namespace devibe::app {

// Opens a file with its usual app, or a folder in the file manager (Explorer / Finder / ...).
bool openWithSystem(const std::filesystem::path& path);

// When the program has nowhere to print (started by double-click, no console and no pipe),
// sends printf / error output to this file instead. Returns true if it did.
// Asks the person to choose a folder with the system's own dialog. Empty if they cancelled.
std::filesystem::path pickFolder(const char* titleUtf8);

// The user's documents folder (where new projects go by default).
std::filesystem::path documentsFolder();

bool sendOutputToLogFileIfNoConsole(const std::filesystem::path& logFile);

}  // namespace devibe::app
