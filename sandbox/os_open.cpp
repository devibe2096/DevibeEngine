#include "os_open.h"

#include <cstdio>
#include <cstdlib>
#include <string>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#endif

namespace devibe::app {

bool sendOutputToLogFileIfNoConsole(const std::filesystem::path& logFile) {
#if defined(_WIN32)
  const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (out != nullptr && out != INVALID_HANDLE_VALUE && GetFileType(out) != FILE_TYPE_UNKNOWN) return false;
  std::error_code ec;
  std::filesystem::create_directories(logFile.parent_path(), ec);
  // A program without a console starts with no usable output streams: reopen them on the file.
  FILE* f = nullptr;
  if (_wfreopen_s(&f, logFile.wstring().c_str(), L"w", stdout) != 0) return false;
  std::setvbuf(stdout, nullptr, _IONBF, 0);  // write at once: the log can be read while running
  FILE* e = nullptr;
  if (_wfreopen_s(&e, logFile.wstring().c_str(), L"a", stderr) == 0) std::setvbuf(stderr, nullptr, _IONBF, 0);
  std::printf("[log] output goes to %ls\n", logFile.wstring().c_str());
  return true;
#else
  (void)logFile;
  return false;  // other systems keep their terminal output
#endif
}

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
