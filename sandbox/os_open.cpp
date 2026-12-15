#define _CRT_SECURE_NO_WARNINGS  // _wfreopen: see sendOutputToLogFileIfNoConsole
#include "os_open.h"

#include <cstdio>
#if defined(_WIN32)
#include <io.h>
#endif
#include <cstdlib>
#include <string>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

namespace devibe::app {

std::filesystem::path pickFolder(const char* titleUtf8) {
#if defined(_WIN32)
  std::filesystem::path result;
  const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  IFileOpenDialog* dialog = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    const std::string t(titleUtf8);
    const std::filesystem::path wtitle(std::u8string(t.begin(), t.end()));
    dialog->SetTitle(wtitle.wstring().c_str());
    if (SUCCEEDED(dialog->Show(GetActiveWindow()))) {
      IShellItem* item = nullptr;
      if (SUCCEEDED(dialog->GetResult(&item))) {
        PWSTR path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
          result = path;
          CoTaskMemFree(path);
        }
        item->Release();
      }
    }
    dialog->Release();
  }
  if (SUCCEEDED(init)) CoUninitialize();
  return result;
#else
#if defined(__APPLE__)
  std::string cmd = "osascript -e 'POSIX path of (choose folder with prompt \"" + std::string(titleUtf8) + "\")' 2>/dev/null";
#else
  std::string cmd = "zenity --file-selection --directory --title=\"" + std::string(titleUtf8) + "\" 2>/dev/null";
#endif
  std::string out;
  if (FILE* pipe = popen(cmd.c_str(), "r")) {
    char buf[1024];
    while (std::fgets(buf, sizeof(buf), pipe)) out += buf;
    pclose(pipe);
  }
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
  return std::filesystem::path(std::u8string(out.begin(), out.end()));
#endif
}

std::filesystem::path documentsFolder() {
#if defined(_WIN32)
  PWSTR path = nullptr;
  std::filesystem::path result;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &path))) result = path;
  CoTaskMemFree(path);
  return result;
#else
  const char* home = std::getenv("HOME");
  return home ? std::filesystem::path(home) / "Documents" : std::filesystem::path(".");
#endif
}

bool sendOutputToLogFileIfNoConsole(const std::filesystem::path& logFile) {
#if defined(_WIN32)
  const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (out != nullptr && out != INVALID_HANDLE_VALUE && GetFileType(out) != FILE_TYPE_UNKNOWN) return false;
  std::error_code ec;
  std::filesystem::create_directories(logFile.parent_path(), ec);
  // A program without a console starts with no usable output streams: reopen them on the file.
  // (_wfreopen, not _wfreopen_s: the "_s" one locks the file, so the second stream could not open
  // it, and printing an error to that broken stream then stopped the program.)
  if (!_wfreopen(logFile.wstring().c_str(), L"w", stdout)) return false;
  std::setvbuf(stdout, nullptr, _IONBF, 0);  // write at once: the log can be read while running
  // stderr: give it a valid stream first, then point it at the same open file as stdout
  if (_wfreopen(L"NUL", L"w", stderr)) {
    _dup2(_fileno(stdout), _fileno(stderr));
    std::setvbuf(stderr, nullptr, _IONBF, 0);
  }
  std::printf("[log] output goes to %ls\n", logFile.wstring().c_str());
  std::fprintf(stderr, "[log] errors go to the same file\n");
  return true;
#else
  (void)logFile;
  return false;  // other systems keep their terminal output
#endif
}

std::filesystem::path currentExecutable() {
#if defined(_WIN32)
  std::wstring buf(32768, L'\0');
  const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  if (n == 0 || n >= buf.size()) return {};
  buf.resize(n);
  return std::filesystem::path(buf);
#else
  std::error_code ec;
  auto p = std::filesystem::read_symlink("/proc/self/exe", ec);  // Linux; empty elsewhere
  return ec ? std::filesystem::path{} : p;
#endif
}

int currentProcessId() {
#if defined(_WIN32)
  return static_cast<int>(GetCurrentProcessId());
#else
  return 0;
#endif
}

bool startProgramInNewWindow(const std::wstring& commandLine, const std::filesystem::path& workingDir) {
#if defined(_WIN32)
  std::wstring cmd = commandLine;  // CreateProcessW may write into it
  STARTUPINFOW si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  const std::wstring dir = workingDir.wstring();
  if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr, dir.c_str(), &si, &pi))
    return false;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
#else
  (void)commandLine;
  (void)workingDir;
  return false;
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
