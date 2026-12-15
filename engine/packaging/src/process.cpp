#include "devibe/packaging/process.h"

#include <chrono>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace devibe::packaging {

#ifdef _WIN32

namespace {
std::wstring wide(const std::string& utf8) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
  std::wstring out(static_cast<std::size_t>(n > 0 ? n - 1 : 0), L'\0');
  if (n > 1) MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, out.data(), n);
  return out;
}

// One argument the way programs take a command line apart (quotes, backslashes before quotes).
std::wstring quoted(const std::wstring& a) {
  if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
  std::wstring out = L"\"";
  std::size_t slashes = 0;
  for (wchar_t c : a) {
    if (c == L'\\') {
      ++slashes;
    } else if (c == L'"') {
      out.append(slashes * 2 + 1, L'\\');
      slashes = 0;
      out.push_back(c);
      continue;
    } else {
      slashes = 0;
    }
    out.push_back(c);
  }
  out.append(slashes, L'\\');
  out.push_back(L'"');
  return out;
}
}  // namespace

ProcessResult runHidden(const std::filesystem::path& program, const std::vector<std::string>& arguments,
                        const std::filesystem::path& workingDir, double timeoutSeconds, const std::atomic<bool>* cancel) {
  ProcessResult result;
  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE readEnd = nullptr, writeEnd = nullptr;
  if (!CreatePipe(&readEnd, &writeEnd, &sa, 1 << 16)) return result;
  SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);
  HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

  std::wstring command = quoted(program.wstring());
  for (const std::string& a : arguments) command += L" " + quoted(wide(a));

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdInput = nul;
  si.hStdOutput = writeEnd;
  si.hStdError = writeEnd;
  PROCESS_INFORMATION pi{};
  const std::wstring dir = workingDir.wstring();
  const BOOL ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                 dir.empty() ? nullptr : dir.c_str(), &si, &pi);
  CloseHandle(writeEnd);
  if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
  if (!ok) {
    CloseHandle(readEnd);
    return result;
  }
  result.started = true;

  const auto start = std::chrono::steady_clock::now();
  auto drain = [&] {
    for (;;) {
      DWORD available = 0;
      if (!PeekNamedPipe(readEnd, nullptr, 0, nullptr, &available, nullptr) || available == 0) return;
      char buf[4096];
      DWORD got = 0;
      if (!ReadFile(readEnd, buf, sizeof(buf), &got, nullptr) || got == 0) return;
      if (result.output.size() < (1u << 20)) result.output.append(buf, got);
    }
  };
  for (;;) {
    const DWORD wait = WaitForSingleObject(pi.hProcess, 50);
    drain();
    if (wait == WAIT_OBJECT_0) break;
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (elapsed > timeoutSeconds || (cancel && cancel->load())) {
      result.timedOut = elapsed > timeoutSeconds;
      TerminateProcess(pi.hProcess, 1);
      WaitForSingleObject(pi.hProcess, 5000);
      break;
    }
  }
  drain();
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  result.exitCode = static_cast<int>(code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  CloseHandle(readEnd);
  return result;
}

#else

ProcessResult runHidden(const std::filesystem::path&, const std::vector<std::string>&, const std::filesystem::path&, double,
                        const std::atomic<bool>*) {
  return {};
}

#endif

}  // namespace devibe::packaging
