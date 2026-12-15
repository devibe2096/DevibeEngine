#pragma once

// Small text helpers shared by the editor's panels.
#include <filesystem>
#include <string>

namespace devibe::app {

// Japanese or English text, by the editor's language.
inline const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

// Paths <-> UTF-8 text (as ImGui and the project files use it).
inline std::string toUtf8(const std::filesystem::path& p) {
  const std::u8string s = p.u8string();
  return {s.begin(), s.end()};
}
inline std::filesystem::path fromUtf8(const std::string& s) {
  return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

}  // namespace devibe::app
