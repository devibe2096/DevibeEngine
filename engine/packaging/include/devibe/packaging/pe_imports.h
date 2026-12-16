#pragma once
// Which DLLs a Windows program needs, read straight from the .exe / .dll file. Used to pick the
// runtime DLLs to ship with a game and to prove that none is missing before it goes to players.

#include <filesystem>
#include <string>
#include <vector>

namespace devibe::packaging {

// The DLL names the file imports ("KERNEL32.dll", "VCRUNTIME140.dll" ...). False if it is not a
// Windows program file.
bool listImportedDlls(const std::filesystem::path& file, std::vector<std::string>& names, std::string* error = nullptr);

enum class DllKind { System, Runtime, Other };
// System: part of every Windows 10 / 11. Runtime: the Visual C++ runtime, which must travel with
// the game (not on a fresh PC). Other: anything else (must be next to the exe).
DllKind classifyDll(const std::string& name);
// True for the debug runtime (ucrtbased.dll, vcruntime140d.dll ...): it may not be given to others.
bool isDebugRuntime(const std::string& name);

struct DependencyReport {
  std::vector<std::string> missing;  // needed, not part of Windows, and not in the folder
  std::vector<std::string> bundled;  // needed and found in the folder
  bool debugRuntime = false;         // built as Debug: fine for a test, not for giving to people
};
// Checks the exe and every DLL in its folder, following what they need in turn.
DependencyReport checkDependencies(const std::filesystem::path& exe);

// The DLLs exe needs that are not part of Windows, found in one of the folders (the first that
// has it), with the ones those need in turn (a DLL from one folder may need one from another).
std::vector<std::filesystem::path> runtimeDllsFor(const std::filesystem::path& exe, const std::vector<std::filesystem::path>& folders);

}  // namespace devibe::packaging
