#pragma once
// Reading compiler output so tools can list errors and jump to their source lines.

#include <string>
#include <vector>

namespace devibe {

struct BuildMessage {
  std::string file;  // as written by the compiler (usually an absolute path)
  int line = 0;
  int column = 0;
  bool isError = false;  // false = warning
  std::string code;      // e.g. "C2065" (MSVC), empty for GCC/Clang
  std::string text;
};

// Understands MSVC   "C:\x\a.cpp(12,3): error C2065: 'foo': undeclared identifier [proj.vcxproj]"
// and GCC / Clang    "/x/a.cpp:12:3: error: 'foo' was not declared"
// Duplicate lines (MSBuild repeats them in its summary) are listed once.
std::vector<BuildMessage> parseBuildLog(const std::string& log);

}  // namespace devibe
