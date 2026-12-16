#pragma once
// Writes the game's icon and version information into a finished .exe (what Explorer shows as
// the picture and under Properties > Details). Windows only; elsewhere these return false.

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "devibe/packaging/icon.h"

namespace devibe::packaging {

struct ExeInfo {
  std::string productName;       // "My Game"
  std::string fileDescription;   // one line; Task Manager shows this as the program's name
  std::string companyName;
  std::string copyright;
  std::string version;           // "1.2.0" as text
  std::string originalFilename;  // "MyGame.exe"
  std::array<std::uint16_t, 4> versionNumbers{1, 0, 0, 0};
};

// icon empty: the picture already in the exe stays.
bool patchExecutable(const std::filesystem::path& exe, const std::vector<IconImage>& icon, const ExeInfo& info,
                     std::string* error = nullptr);

// One text from the version information ("ProductName", "FileVersion", "CompanyName" ...).
bool readVersionString(const std::filesystem::path& exe, const std::string& name, std::string& out);
// How many pictures the exe's main icon has (0 = none or not readable).
int iconImageCount(const std::filesystem::path& exe);

// The bytes of a VERSIONINFO resource (made by hand: no resource compiler needed).
std::vector<std::uint8_t> buildVersionResource(const ExeInfo& info);

}  // namespace devibe::packaging
