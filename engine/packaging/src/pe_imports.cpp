#include "devibe/packaging/pe_imports.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>

#include "devibe/packaging/settings.h"

namespace devibe::packaging {

namespace fs = std::filesystem;

namespace {

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

struct Section {
  std::uint32_t virtualAddress = 0, virtualSize = 0, rawOffset = 0, rawSize = 0;
};

class PeFile {
 public:
  bool open(const fs::path& file) {
    std::ifstream f(file, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    const std::streamoff size = f.tellg();
    // only the headers and the import tables are read, but those can sit anywhere: keep it simple
    if (size <= 0 || size > 512ll * 1024 * 1024) return false;
    data_.resize(static_cast<std::size_t>(size));
    f.seekg(0);
    f.read(reinterpret_cast<char*>(data_.data()), size);
    return static_cast<bool>(f) && parse();
  }

  std::vector<std::string> imports() const {
    std::vector<std::string> out;
    for (std::uint32_t rva : {importRva_, delayRva_}) {
      if (!rva) continue;
      const bool delay = rva == delayRva_ && rva != importRva_;
      const std::size_t entrySize = delay ? 32 : 20, nameAt = delay ? 4 : 12;
      for (std::size_t at = offsetOf(rva); at && at + entrySize <= data_.size(); at += entrySize) {
        bool allZero = true;
        for (std::size_t i = 0; i < entrySize; ++i) allZero = allZero && data_[at + i] == 0;
        if (allZero) break;
        const std::size_t name = offsetOf(u32(at + nameAt));
        if (!name) continue;
        std::string s;
        for (std::size_t i = name; i < data_.size() && data_[i] && s.size() < 260; ++i) s.push_back(static_cast<char>(data_[i]));
        if (!s.empty()) out.push_back(std::move(s));
      }
    }
    return out;
  }

 private:
  std::uint32_t u16(std::size_t at) const { return at + 2 <= data_.size() ? data_[at] | (data_[at + 1] << 8) : 0u; }
  std::uint32_t u32(std::size_t at) const { return at + 4 <= data_.size() ? u16(at) | (u16(at + 2) << 16) : 0u; }

  bool parse() {
    if (data_.size() < 0x40 || data_[0] != 'M' || data_[1] != 'Z') return false;
    const std::size_t pe = u32(0x3C);
    if (pe + 24 > data_.size() || u32(pe) != 0x00004550) return false;
    const std::uint32_t sections = u16(pe + 6), optionalSize = u16(pe + 20);
    const std::size_t optional = pe + 24;
    const std::uint32_t magic = u16(optional);
    if (magic != 0x10B && magic != 0x20B) return false;
    const std::size_t dirs = optional + (magic == 0x20B ? 112 : 96);
    const std::uint32_t dirCount = u32(dirs - 4);
    if (dirCount > 1) importRva_ = u32(dirs + 8);
    if (dirCount > 13) delayRva_ = u32(dirs + 13 * 8);
    const std::size_t table = optional + optionalSize;
    for (std::uint32_t i = 0; i < sections; ++i) {
      const std::size_t s = table + static_cast<std::size_t>(i) * 40;
      if (s + 40 > data_.size()) return false;
      sections_.push_back({u32(s + 12), u32(s + 8), u32(s + 20), u32(s + 16)});
    }
    return true;
  }

  // Where in the file an address of the loaded program is (0 = nowhere).
  std::size_t offsetOf(std::uint32_t rva) const {
    for (const Section& s : sections_) {
      const std::uint32_t span = std::max(s.virtualSize, s.rawSize);
      if (rva >= s.virtualAddress && rva < s.virtualAddress + span) {
        const std::size_t at = static_cast<std::size_t>(rva - s.virtualAddress) + s.rawOffset;
        return at < data_.size() ? at : 0;
      }
    }
    return 0;
  }

  std::vector<std::uint8_t> data_;
  std::vector<Section> sections_;
  std::uint32_t importRva_ = 0, delayRva_ = 0;
};

}  // namespace

bool listImportedDlls(const fs::path& file, std::vector<std::string>& names, std::string* error) {
  names.clear();
  PeFile pe;
  if (!pe.open(file)) {
    if (error) *error = "Windows のプログラムではありません: " + pathToUtf8(file);
    return false;
  }
  names = pe.imports();
  return true;
}

bool isDebugRuntime(const std::string& nameIn) {
  std::string n = lower(nameIn);
  if (n.size() > 4 && n.compare(n.size() - 4, 4, ".dll") == 0) n.resize(n.size() - 4);
  if (n == "ucrtbased") return true;
  // msvcp140d, vcruntime140_1d, msvcp140d_atomic_wait ...: the release names never have a "d" there
  for (const char* prefix : {"vcruntime", "msvcp", "concrt", "vccorlib"})
    if (n.rfind(prefix, 0) == 0) return n.find("140d") != std::string::npos || n.back() == 'd';
  return n.rfind("clang_rt.asan", 0) == 0;  // the memory checker's DLL: a development build too
}

DllKind classifyDll(const std::string& nameIn) {
  const std::string n = lower(nameIn);
  if (isDebugRuntime(n)) return DllKind::Runtime;
  for (const char* prefix : {"vcruntime", "msvcp", "concrt", "vccorlib", "vcomp", "vcamp", "mfc"})
    if (n.rfind(prefix, 0) == 0) return DllKind::Runtime;
  if (n.rfind("api-ms-win-", 0) == 0 || n.rfind("ext-ms-", 0) == 0) return DllKind::System;
  // what the engine and its libraries use; all of it is part of Windows 10 and 11
  for (const char* s : {"kernel32.dll", "user32.dll",   "gdi32.dll",    "shell32.dll",  "ole32.dll",    "oleaut32.dll",
                        "advapi32.dll", "winmm.dll",    "imm32.dll",    "version.dll",  "setupapi.dll", "opengl32.dll",
                        "ucrtbase.dll", "ntdll.dll",    "comdlg32.dll", "comctl32.dll", "shlwapi.dll",  "dwmapi.dll",
                        "uxtheme.dll",  "ws2_32.dll",   "bcrypt.dll",   "crypt32.dll",  "hid.dll",      "cfgmgr32.dll",
                        "dinput8.dll",  "xinput1_4.dll", "xinput9_1_0.dll", "dxgi.dll", "d3d11.dll",    "d3d12.dll",
                        "mmdevapi.dll", "avrt.dll",     "dsound.dll",   "msvcrt.dll",   "rpcrt4.dll",   "secur32.dll",
                        "userenv.dll",  "powrprof.dll", "glu32.dll",    "kernelbase.dll", "sechost.dll", "wtsapi32.dll",
                        "iphlpapi.dll", "psapi.dll",    "dbghelp.dll",  "msimg32.dll",  "winhttp.dll",  "wininet.dll",
                        "urlmon.dll",   "propsys.dll",  "combase.dll",  "shcore.dll",   "netapi32.dll", "dwrite.dll",
                        "d2d1.dll",     "gdiplus.dll",  "winspool.drv", "mswsock.dll",  "ncrypt.dll",   "wldap32.dll"})
    if (n == s) return DllKind::System;
  return DllKind::Other;
}

DependencyReport checkDependencies(const fs::path& exe) {
  DependencyReport report;
  const fs::path dir = exe.parent_path();
  std::error_code ec;
  std::vector<fs::path> todo{exe};
  std::set<std::string> seen, missing, bundled;
  while (!todo.empty()) {
    const fs::path file = todo.back();
    todo.pop_back();
    std::vector<std::string> names;
    if (!listImportedDlls(file, names)) continue;
    for (const std::string& name : names) {
      const std::string key = lower(name);
      if (!seen.insert(key).second) continue;
      if (isDebugRuntime(key)) report.debugRuntime = true;
      const fs::path local = dir / name;
      if (fs::is_regular_file(local, ec)) {
        bundled.insert(name);
        todo.push_back(local);
      } else if (classifyDll(key) != DllKind::System) {
        missing.insert(name);
      }
    }
  }
  report.missing.assign(missing.begin(), missing.end());
  report.bundled.assign(bundled.begin(), bundled.end());
  return report;
}

std::vector<fs::path> runtimeDllsFor(const fs::path& exe, const std::vector<fs::path>& folders) {
  std::vector<fs::path> out;
  std::error_code ec;
  std::vector<fs::path> todo{exe};
  std::set<std::string> seen;
  while (!todo.empty()) {
    const fs::path file = todo.back();
    todo.pop_back();
    std::vector<std::string> names;
    if (!listImportedDlls(file, names)) continue;
    for (const std::string& name : names) {
      if (!seen.insert(lower(name)).second) continue;
      if (classifyDll(name) == DllKind::System) continue;
      for (const fs::path& folder : folders) {
        const fs::path candidate = folder / name;
        if (!fs::is_regular_file(candidate, ec)) continue;
        out.push_back(candidate);
        todo.push_back(candidate);
        break;
      }
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

}  // namespace devibe::packaging
