#pragma once
// The files SteamPipe (Steam's upload tool, steamcmd) reads. Nothing here talks to Steam: the
// upload is done by the person, with their own account, by running the .bat this writes.
//
//   steam/
//     content/                     the game, exactly as players get it
//     scripts/app_build_<app>.vdf          the upload
//     scripts/app_build_<app>_preview.vdf  the same with "Preview" "1": checks, uploads nothing
//     scripts/depot_build_<depot>.vdf      which files go into the depot
//     output/                      steamcmd's logs and cache
//     upload_steam.bat, check_steam.bat, README_Steam.txt

#include <string>

#include "devibe/packaging/settings.h"

namespace devibe::packaging {

std::string steamAppBuildFileName(const SteamSettings& steam, bool preview);
std::string steamDepotBuildFileName(const SteamSettings& steam);

// description: what the build is called in the list on Steamworks.
std::string steamAppBuildVdf(const SteamSettings& steam, const std::string& description, bool preview);
std::string steamDepotBuildVdf(const SteamSettings& steam);
// preview: the .bat that only checks.
std::string steamUploadBat(const SteamSettings& steam, bool preview);
std::string steamReadme(const PackageSettings& settings);

}  // namespace devibe::packaging
