#pragma once
// Setup.exe for download shops: the installer program (tools/setup_stub, built with the engine as
// DevibeSetupStub.exe) with the game's zip stuck to its end. No other tool is needed.
//
//   [ stub .exe ][ install.json ][ game .zip ][ footer ]
//
// The stub finds the footer at the end of its own file, reads install.json (name, version,
// publisher, which exe to start) and unpacks the zip where the person chooses.

#include <cstdint>
#include <filesystem>
#include <string>

#include "devibe/packaging/exe_resources.h"
#include "devibe/packaging/settings.h"

namespace devibe::packaging {

inline constexpr const char* kSetupStubName = "DevibeSetupStub.exe";
inline constexpr char kInstallerMagic[8] = {'D', 'V', 'B', 'S', 'E', 'T', 'U', 'P'};
// The last 32 bytes of a Setup.exe: magic, where install.json starts, its size, where the zip
// starts (all from the start of the file, 64-bit little endian).
inline constexpr std::size_t kInstallerFooterSize = 32;

struct InstallerFooter {
  std::uint64_t infoOffset = 0, infoSize = 0, zipOffset = 0;
};

// The text the stub reads (JSON, UTF-8). zipFolder: the top folder inside the zip that holds the game.
std::string installerInfoJson(const PackageSettings& settings, const std::string& zipFolder, std::uintmax_t installedBytes);

// stub + info + zip + footer -> out, then the game's icon and version are written into it
// (before the payload is attached, so the stub stays a correct program file).
bool buildInstaller(const std::filesystem::path& stub, const std::filesystem::path& zip, const std::filesystem::path& out,
                    const std::string& infoJson, const std::vector<IconImage>& icon, const ExeInfo& exeInfo,
                    std::string* error = nullptr);

// Reads the footer back (checks, tests). False if the file is not one of our installers.
bool readInstallerFooter(const std::filesystem::path& setupExe, InstallerFooter& out);

}  // namespace devibe::packaging
