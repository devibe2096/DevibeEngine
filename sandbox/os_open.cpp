#include "os_open.h"

#include <cstdlib>
#include <string>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#endif

namespace devibe::app {

bool openWithSystem(const std::filesystem::path& path) {
#if defined(_WIN32)
  const auto result = reinterpret_cast<INT_PTR>(
      ShellExecuteW(nullptr, L"open", path.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL));
  return result > 32;
#elif defined(__APPLE__)
  return std::system(("open \"" + path.string() + "\" &").c_str()) == 0;
#else
  return std::system(("xdg-open \"" + path.string() + "\" &").c_str()) == 0;
#endif
}

}  // namespace devibe::app
