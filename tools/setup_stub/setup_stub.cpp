// DevibeSetupStub: the program inside every Setup.exe that Devibe Engine's export makes.
//
// A Setup.exe is this program with a game stuck to its end (engine/packaging installer.h):
//   [ this exe ][ install.json ][ game .zip ][ 32-byte footer ]
// It installs for the person who runs it (no administrator rights): unpacks the zip into
// %LOCALAPPDATA%\Programs\<game> (or where they choose), makes a Start menu entry (and a desktop
// shortcut if wanted), lists the game under Windows' installed apps, and leaves uninstall.exe
// (this same program without the game) with uninstall.dat (what was installed) next to the game.
//
// Command line:
//   Setup.exe [/S] [/D=folder] [/TEST] [/NODESKTOP]
//     /S          no window (exit code 0 = installed)
//     /D=folder   where to install
//     /TEST       no shortcuts and no entry in Windows' list of apps (the engine's own tests)
//   uninstall.exe [/S] [/WAIT]
//     /WAIT       come back only when the game's files, shortcuts and list entry are removed.
//                 (A copy in the temp folder does the work, because a running program cannot
//                 delete itself; uninstall.exe and the then empty folder go a few seconds later.)
//
// Needs only Windows: static C runtime, no engine code. stb_image (public domain / MIT) unpacks.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>

#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include <stb_image.h>  // only stbi_zlib_decode_noheader_buffer is used (zip = deflate)

namespace {

// ---------------------------------------------------------------- small helpers

bool g_japanese = true;
const wchar_t* T(const wchar_t* ja, const wchar_t* en) { return g_japanese ? ja : en; }

std::wstring wide(const std::string& utf8) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
  std::wstring out(static_cast<std::size_t>(std::max(0, n)), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), n);
  return out;
}
std::string narrow(const std::wstring& w) {
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<std::size_t>(std::max(0, n)), '\0');
  if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
  return out;
}

// Lines for whoever started us with a pipe (the engine's tests). A window program has no console.
void say(const std::wstring& text) {
  const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (!out || out == INVALID_HANDLE_VALUE) return;
  const std::string line = narrow(text) + "\n";
  DWORD written = 0;
  WriteFile(out, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
}

std::wstring ownPath() {
  std::wstring buf(32768, L'\0');
  const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  buf.resize(n);
  return buf;
}

std::wstring parentOf(const std::wstring& path) {
  const std::size_t slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

std::wstring knownFolder(REFKNOWNFOLDERID id) {
  PWSTR p = nullptr;
  std::wstring out;
  if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &p)) && p) out = p;
  if (p) CoTaskMemFree(p);
  return out;
}

bool fileExists(const std::wstring& path) {
  const DWORD a = GetFileAttributesW(path.c_str());
  return a != INVALID_FILE_ATTRIBUTES;
}
bool isDirectory(const std::wstring& path) {
  const DWORD a = GetFileAttributesW(path.c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool makeDirectories(const std::wstring& dir) {
  if (dir.empty() || isDirectory(dir)) return true;
  const std::wstring parent = parentOf(dir);
  if (!parent.empty() && parent != dir && !makeDirectories(parent)) return false;
  return CreateDirectoryW(dir.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

std::uint32_t crc32(const std::uint8_t* data, std::size_t size, std::uint32_t previous = 0) {
  static std::uint32_t table[256];
  static bool made = false;
  if (!made) {
    for (std::uint32_t i = 0; i < 256; ++i) {
      std::uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    made = true;
  }
  std::uint32_t c = previous ^ 0xFFFFFFFFu;
  for (std::size_t i = 0; i < size; ++i) c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

// ---------------------------------------------------------------- reading our own file

class Reader {
 public:
  explicit Reader(const std::wstring& path)
      : handle_(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr)) {}
  ~Reader() {
    if (ok()) CloseHandle(handle_);
  }
  bool ok() const { return handle_ != INVALID_HANDLE_VALUE; }
  std::uint64_t size() const {
    LARGE_INTEGER s{};
    return ok() && GetFileSizeEx(handle_, &s) ? static_cast<std::uint64_t>(s.QuadPart) : 0;
  }
  bool read(std::uint64_t offset, void* out, std::size_t bytes) {
    LARGE_INTEGER at{};
    at.QuadPart = static_cast<LONGLONG>(offset);
    if (!ok() || !SetFilePointerEx(handle_, at, nullptr, FILE_BEGIN)) return false;
    auto* p = static_cast<std::uint8_t*>(out);
    while (bytes > 0) {
      const DWORD want = static_cast<DWORD>(std::min<std::size_t>(bytes, 1u << 20));
      DWORD got = 0;
      if (!ReadFile(handle_, p, want, &got, nullptr) || got == 0) return false;
      p += got;
      bytes -= got;
    }
    return true;
  }

 private:
  HANDLE handle_;
};

std::uint32_t get16(const std::uint8_t* p) { return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8); }
std::uint32_t get32(const std::uint8_t* p) { return get16(p) | (get16(p + 2) << 16); }
std::uint64_t get64(const std::uint8_t* p) { return get32(p) | (static_cast<std::uint64_t>(get32(p + 4)) << 32); }

struct Payload {
  bool present = false;
  std::uint64_t infoOffset = 0, infoSize = 0, zipOffset = 0, fileSize = 0;
};

Payload findPayload(Reader& self) {
  Payload p;
  p.fileSize = self.size();
  std::uint8_t footer[32];
  if (p.fileSize < 32 || !self.read(p.fileSize - 32, footer, 32) || std::memcmp(footer, "DVBSETUP", 8) != 0) return p;
  p.infoOffset = get64(footer + 8);
  p.infoSize = get64(footer + 16);
  p.zipOffset = get64(footer + 24);
  p.present = p.infoOffset + p.infoSize == p.zipOffset && p.zipOffset < p.fileSize && p.infoSize < (1u << 20);
  return p;
}

// One value of install.json (a flat object written by the engine): "key":"text" or "key":number.
std::string jsonValue(const std::string& json, const char* key) {
  const std::string needle = std::string("\"") + key + "\":";
  std::size_t at = json.find(needle);
  if (at == std::string::npos) return {};
  at += needle.size();
  while (at < json.size() && json[at] == ' ') ++at;
  std::string out;
  if (at < json.size() && json[at] == '"') {
    for (++at; at < json.size() && json[at] != '"'; ++at) {
      if (json[at] != '\\' || at + 1 >= json.size()) {
        out.push_back(json[at]);
        continue;
      }
      const char e = json[++at];
      if (e == 'n') out.push_back('\n');
      else if (e == 't') out.push_back('\t');
      else if (e == 'r') out.push_back('\r');
      else if (e == 'u' && at + 4 < json.size()) {
        const unsigned cp = static_cast<unsigned>(std::strtoul(json.substr(at + 1, 4).c_str(), nullptr, 16));
        at += 4;
        const wchar_t w[2] = {static_cast<wchar_t>(cp), 0};
        out += narrow(w);  // (the engine writes text as UTF-8; \u only appears for control characters)
      } else {
        out.push_back(e);  // \" \\ \/
      }
    }
  } else {
    while (at < json.size() && json[at] != ',' && json[at] != '}') out.push_back(json[at++]);
  }
  return out;
}

struct Info {
  std::wstring name, version, publisher, executable, folder, installDir, id;
  std::uint64_t bytes = 0;
};

struct ZipItem {
  std::string name;
  std::uint32_t crc = 0, packed = 0, size = 0, header = 0;
  std::uint32_t method = 0;
};

bool readZipList(Reader& self, const Payload& p, std::vector<ZipItem>& out) {
  const std::uint64_t zipSize = p.fileSize - 32 - p.zipOffset;
  if (zipSize < 22) return false;
  const std::uint64_t tailSize = std::min<std::uint64_t>(zipSize, 65557);
  std::vector<std::uint8_t> tail(static_cast<std::size_t>(tailSize));
  if (!self.read(p.zipOffset + zipSize - tailSize, tail.data(), tail.size())) return false;
  std::size_t end = std::string::npos;
  for (std::size_t i = tail.size() - 22 + 1; i-- > 0;) {
    if (get32(&tail[i]) == 0x06054b50) {
      end = i;
      break;
    }
  }
  if (end == std::string::npos) return false;
  const std::uint32_t count = get16(&tail[end + 10]), dirSize = get32(&tail[end + 12]), dirOffset = get32(&tail[end + 16]);
  std::vector<std::uint8_t> dir(dirSize);
  if (dirSize && !self.read(p.zipOffset + dirOffset, dir.data(), dir.size())) return false;
  std::size_t at = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    if (at + 46 > dir.size() || get32(&dir[at]) != 0x02014b50) return false;
    ZipItem item;
    item.method = get16(&dir[at + 10]);
    item.crc = get32(&dir[at + 16]);
    item.packed = get32(&dir[at + 20]);
    item.size = get32(&dir[at + 24]);
    const std::size_t nameLen = get16(&dir[at + 28]), extraLen = get16(&dir[at + 30]), commentLen = get16(&dir[at + 32]);
    item.header = get32(&dir[at + 42]);
    if (at + 46 + nameLen > dir.size()) return false;
    item.name.assign(reinterpret_cast<const char*>(&dir[at + 46]), nameLen);
    out.push_back(std::move(item));
    at += 46 + nameLen + extraLen + commentLen;
  }
  return true;
}

// Unpacks one file of the zip to `target`. Big stored files are copied in pieces.
bool extractItem(Reader& self, const Payload& p, const ZipItem& item, const std::wstring& target) {
  std::uint8_t local[30];
  const std::uint64_t headerAt = p.zipOffset + item.header;
  if (!self.read(headerAt, local, 30) || get32(local) != 0x04034b50) return false;
  const std::uint64_t dataAt = headerAt + 30 + get16(local + 26) + get16(local + 28);
  makeDirectories(parentOf(target));
  const HANDLE out = CreateFileW(target.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (out == INVALID_HANDLE_VALUE) return false;
  bool ok = true;
  std::uint32_t crc = 0;
  auto write = [&](const std::uint8_t* data, std::size_t bytes) {
    while (ok && bytes > 0) {
      const DWORD want = static_cast<DWORD>(std::min<std::size_t>(bytes, 1u << 20));
      DWORD done = 0;
      ok = WriteFile(out, data, want, &done, nullptr) && done == want;
      data += want;
      bytes -= want;
    }
  };
  if (item.method == 0) {
    std::vector<std::uint8_t> buf(1 << 20);
    for (std::uint64_t done = 0; ok && done < item.size;) {
      const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(buf.size(), item.size - done));
      ok = self.read(dataAt + done, buf.data(), n);
      if (ok) crc = crc32(buf.data(), n, crc);
      write(buf.data(), n);
      done += n;
    }
  } else if (item.method == 8 && item.size < 0x7FFFFFFFu && item.packed < 0x7FFFFFFFu) {
    std::vector<std::uint8_t> packed(item.packed), plain(item.size);
    ok = self.read(dataAt, packed.data(), packed.size());
    if (ok) {
      const int n = stbi_zlib_decode_noheader_buffer(reinterpret_cast<char*>(plain.data()), static_cast<int>(plain.size()),
                                                     reinterpret_cast<const char*>(packed.data()), static_cast<int>(packed.size()));
      ok = n == static_cast<int>(item.size);
    }
    if (ok) crc = crc32(plain.data(), plain.size());
    write(plain.data(), plain.size());
  } else {
    ok = false;
  }
  CloseHandle(out);
  if (ok && crc != item.crc) ok = false;  // the download was damaged
  if (!ok) DeleteFileW(target.c_str());
  return ok;
}

// ---------------------------------------------------------------- options

struct Options {
  bool silent = false, test = false, noDesktop = false, wait = false;
  std::wstring dir;      // /D=
  std::wstring cleanup;  // /CLEANUP= : we are the temp copy that finishes an uninstall
  std::wstring shot;     // /SHOT=file.bmp : draw the window into a picture without showing it (the engine's checks)
  int page = 0;          // /PAGE=0..2 with /SHOT: options, installing, done
};

Options parseOptions() {
  Options o;
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  for (int i = 1; argv && i < argc; ++i) {
    const std::wstring a = argv[i];
    if (!_wcsicmp(a.c_str(), L"/S")) o.silent = true;
    else if (!_wcsicmp(a.c_str(), L"/TEST")) o.test = true;
    else if (!_wcsicmp(a.c_str(), L"/NODESKTOP")) o.noDesktop = true;
    else if (!_wcsicmp(a.c_str(), L"/WAIT")) o.wait = true;
    else if (!_wcsnicmp(a.c_str(), L"/D=", 3)) o.dir = a.substr(3);
    else if (!_wcsnicmp(a.c_str(), L"/CLEANUP=", 9)) o.cleanup = a.substr(9);
    else if (!_wcsnicmp(a.c_str(), L"/SHOT=", 6)) o.shot = a.substr(6);
    else if (!_wcsnicmp(a.c_str(), L"/PAGE=", 6)) o.page = _wtoi(a.c_str() + 6);
  }
  if (argv) LocalFree(argv);
  while (!o.dir.empty() && (o.dir.back() == L'\\' || o.dir.back() == L'/')) o.dir.pop_back();
  return o;
}

std::wstring uninstallKey(const std::wstring& id) { return L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\" + id; }

// Where an earlier version was installed ("" if never).
std::wstring installedLocation(const std::wstring& id) {
  wchar_t buf[1024];
  DWORD size = sizeof(buf);
  if (RegGetValueW(HKEY_CURRENT_USER, uninstallKey(id).c_str(), L"InstallLocation", RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS)
    return buf;
  return {};
}

std::wstring defaultInstallDir(const Info& info) {
  const std::wstring before = installedLocation(info.id);
  if (!before.empty() && isDirectory(before)) return before;
  std::wstring base = knownFolder(FOLDERID_UserProgramFiles);  // %LOCALAPPDATA%\Programs
  if (base.empty()) base = knownFolder(FOLDERID_LocalAppData) + L"\\Programs";
  return base + L"\\" + info.installDir;
}

bool createShortcut(const std::wstring& link, const std::wstring& target, const std::wstring& workDir, const std::wstring& description) {
  IShellLinkW* shell = nullptr;
  if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shell)))) return false;
  shell->SetPath(target.c_str());
  shell->SetWorkingDirectory(workDir.c_str());
  shell->SetDescription(description.c_str());
  shell->SetIconLocation(target.c_str(), 0);
  IPersistFile* file = nullptr;
  bool ok = false;
  if (SUCCEEDED(shell->QueryInterface(IID_PPV_ARGS(&file)))) {
    ok = SUCCEEDED(file->Save(link.c_str(), TRUE));
    file->Release();
  }
  shell->Release();
  return ok;
}

void setRegText(HKEY key, const wchar_t* name, const std::wstring& value) {
  RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}
void setRegNumber(HKEY key, const wchar_t* name, DWORD value) {
  RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

// ---------------------------------------------------------------- what was installed (uninstall.dat)

struct Record {
  std::wstring name, id;
  bool test = false;
  std::vector<std::wstring> files;      // relative to the install folder
  std::vector<std::wstring> shortcuts;  // full paths
};

bool writeRecord(const std::wstring& dir, const Record& r) {
  std::wstring text = L"name=" + r.name + L"\n" + L"id=" + r.id + L"\n" + L"test=" + (r.test ? L"1" : L"0") + L"\n";
  for (const auto& f : r.files) text += L"file=" + f + L"\n";
  for (const auto& s : r.shortcuts) text += L"shortcut=" + s + L"\n";
  const std::string bytes = narrow(text);
  const HANDLE out = CreateFileW((dir + L"\\uninstall.dat").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (out == INVALID_HANDLE_VALUE) return false;
  DWORD done = 0;
  const bool ok = WriteFile(out, bytes.data(), static_cast<DWORD>(bytes.size()), &done, nullptr) && done == bytes.size();
  CloseHandle(out);
  return ok;
}

bool readRecord(const std::wstring& dir, Record& r) {
  Reader in(dir + L"\\uninstall.dat");
  if (!in.ok()) return false;
  std::string bytes(static_cast<std::size_t>(std::min<std::uint64_t>(in.size(), 64u << 20)), '\0');
  if (!bytes.empty() && !in.read(0, bytes.data(), bytes.size())) return false;
  const std::wstring text = wide(bytes);
  for (std::size_t at = 0; at < text.size();) {
    std::size_t end = text.find(L'\n', at);
    if (end == std::wstring::npos) end = text.size();
    const std::wstring line = text.substr(at, end - at);
    at = end + 1;
    const std::size_t eq = line.find(L'=');
    if (eq == std::wstring::npos) continue;
    const std::wstring key = line.substr(0, eq), value = line.substr(eq + 1);
    if (key == L"name") r.name = value;
    else if (key == L"id") r.id = value;
    else if (key == L"test") r.test = value == L"1";
    else if (key == L"file") r.files.push_back(value);
    else if (key == L"shortcut") r.shortcuts.push_back(value);
  }
  return !r.name.empty();
}

// A path from the record or the zip must stay inside the install folder.
bool safeRelative(const std::wstring& rel) {
  if (rel.empty() || rel[0] == L'\\' || rel[0] == L'/' || rel.find(L':') != std::wstring::npos) return false;
  for (std::size_t at = 0; at <= rel.size();) {
    std::size_t end = rel.find_first_of(L"\\/", at);
    if (end == std::wstring::npos) end = rel.size();
    if (rel.compare(at, end - at, L"..") == 0) return false;
    at = end + 1;
  }
  return true;
}

// Deletes the listed files, then the folders that became empty (never anything the person added).
void removeInstalledFiles(const std::wstring& dir, const std::vector<std::wstring>& files) {
  std::vector<std::wstring> folders;
  for (const std::wstring& rel : files) {
    if (!safeRelative(rel)) continue;
    const std::wstring full = dir + L"\\" + rel;
    SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(full.c_str());
    for (std::wstring p = parentOf(full); p.size() > dir.size(); p = parentOf(p)) folders.push_back(p);
  }
  std::sort(folders.begin(), folders.end(), [](const std::wstring& a, const std::wstring& b) { return a.size() > b.size(); });
  folders.erase(std::unique(folders.begin(), folders.end()), folders.end());
  for (const std::wstring& f : folders) RemoveDirectoryW(f.c_str());  // fails (and stays) when not empty
}

// ---------------------------------------------------------------- install

struct InstallRequest {
  std::wstring dir;
  bool desktopShortcut = true;
  bool test = false;
};

using ProgressFn = void (*)(int permille, const std::wstring& file, void* user);

// Returns "" when the game is installed, else what went wrong (and nothing is left half done).
std::wstring install(Reader& self, const Payload& payload, const Info& info, const InstallRequest& req, const std::atomic<bool>& cancel,
                     ProgressFn progress, void* user) {
  std::vector<ZipItem> items;
  if (!readZipList(self, payload, items) || items.empty())
    return T(L"このセットアップファイルは壊れています。もう一度ダウンロードしてください。", L"This setup file is damaged. Please download it again.");
  if (!makeDirectories(req.dir)) return std::wstring(T(L"フォルダーを作れません: ", L"Cannot create the folder: ")) + req.dir;

  ULARGE_INTEGER freeBytes{};
  if (GetDiskFreeSpaceExW(req.dir.c_str(), &freeBytes, nullptr, nullptr) && freeBytes.QuadPart < info.bytes + (16u << 20))
    return T(L"ディスクの空きが足りません。", L"Not enough free disk space.");

  // an earlier version in the same folder: take its files out first, so files that no longer exist do not stay
  {
    Record old;
    if (readRecord(req.dir, old) && old.id == info.id) removeInstalledFiles(req.dir, old.files);
  }

  Record record;
  record.name = info.name;
  record.id = info.id;
  record.test = req.test;
  const std::string prefix = narrow(info.folder) + "/";
  std::uint64_t total = 0, done = 0;
  for (const ZipItem& item : items) total += item.size;
  std::wstring error;
  for (const ZipItem& item : items) {
    if (cancel.load()) {
      error = T(L"キャンセルしました。", L"Cancelled.");
      break;
    }
    if (item.name.compare(0, prefix.size(), prefix) != 0 || item.name.size() == prefix.size() || item.name.back() == '/') continue;
    std::wstring rel = wide(item.name.substr(prefix.size()));
    std::replace(rel.begin(), rel.end(), L'/', L'\\');
    if (!safeRelative(rel)) continue;
    if (progress) progress(total ? static_cast<int>(done * 1000 / total) : 0, rel, user);
    if (!extractItem(self, payload, item, req.dir + L"\\" + rel)) {
      error = std::wstring(T(L"書き込めません: ", L"Cannot write: ")) + rel + L"\n" +
              T(L"ゲームが起動中なら閉じてから、もう一度試してください。", L"If the game is running, close it and try again.");
      break;
    }
    record.files.push_back(rel);
    done += item.size;
  }

  const std::wstring exe = req.dir + L"\\" + info.executable;
  if (error.empty() && !fileExists(exe)) error = T(L"このセットアップファイルにはゲームが入っていません。", L"This setup file holds no game.");

  // uninstall.exe: this program without the game at its end
  if (error.empty()) {
    const std::wstring target = req.dir + L"\\uninstall.exe";
    const HANDLE out = CreateFileW(target.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool ok = out != INVALID_HANDLE_VALUE;
    std::vector<std::uint8_t> buf(1 << 20);
    for (std::uint64_t at = 0; ok && at < payload.infoOffset;) {
      const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(buf.size(), payload.infoOffset - at));
      DWORD written = 0;
      ok = self.read(at, buf.data(), n) && WriteFile(out, buf.data(), static_cast<DWORD>(n), &written, nullptr) && written == n;
      at += n;
    }
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (!ok) error = T(L"アンインストーラーを書き込めません。", L"Cannot write the uninstaller.");
  }

  if (!error.empty()) {  // leave nothing half installed
    removeInstalledFiles(req.dir, record.files);
    DeleteFileW((req.dir + L"\\uninstall.exe").c_str());
    RemoveDirectoryW(req.dir.c_str());
    return error;
  }
  if (progress) progress(1000, L"", user);

  if (!req.test) {
    const std::wstring startMenu = knownFolder(FOLDERID_Programs);
    if (!startMenu.empty()) {
      const std::wstring link = startMenu + L"\\" + info.name + L".lnk";
      if (createShortcut(link, exe, req.dir, info.name)) record.shortcuts.push_back(link);
    }
    if (req.desktopShortcut) {
      const std::wstring desktop = knownFolder(FOLDERID_Desktop);
      const std::wstring link = desktop + L"\\" + info.name + L".lnk";
      if (!desktop.empty() && createShortcut(link, exe, req.dir, info.name)) record.shortcuts.push_back(link);
    }
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, uninstallKey(info.id).c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
      const std::wstring uninstall = L"\"" + req.dir + L"\\uninstall.exe\"";
      setRegText(key, L"DisplayName", info.name);
      setRegText(key, L"DisplayVersion", info.version);
      setRegText(key, L"Publisher", info.publisher);
      setRegText(key, L"InstallLocation", req.dir);
      setRegText(key, L"DisplayIcon", exe);
      setRegText(key, L"UninstallString", uninstall);
      setRegText(key, L"QuietUninstallString", uninstall + L" /S");
      setRegNumber(key, L"NoModify", 1);
      setRegNumber(key, L"NoRepair", 1);
      setRegNumber(key, L"EstimatedSize", static_cast<DWORD>(std::min<std::uint64_t>(info.bytes / 1024, 0xFFFFFFFFu)));
      RegCloseKey(key);
    }
  }
  if (!writeRecord(req.dir, record)) return T(L"インストールの記録を書けません。", L"Cannot write the install record.");
  return {};
}

// ---------------------------------------------------------------- uninstall

bool startProcess(const std::wstring& commandLine, bool hidden, HANDLE* process = nullptr) {
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::wstring cmd = commandLine;
  if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, hidden ? CREATE_NO_WINDOW : 0, nullptr, nullptr, &si, &pi)) return false;
  CloseHandle(pi.hThread);
  if (process) *process = pi.hProcess;
  else CloseHandle(pi.hProcess);
  return true;
}

// The temp copy's job: remove everything the record lists, then the record, uninstall.exe and the folder.
int cleanup(const Options& opt) {
  const std::wstring& dir = opt.cleanup;
  Record r;
  if (!readRecord(dir, r)) return 1;
  removeInstalledFiles(dir, r.files);
  DeleteFileW((dir + L"\\uninstall.dat").c_str());
  // the uninstall.exe that started us is closing (with /WAIT it stays open until we are done:
  // then it is left to the last step below)
  for (int tries = 0; !opt.wait && tries < 30; ++tries) {
    if (DeleteFileW((dir + L"\\uninstall.exe").c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND) break;
    Sleep(100);
  }
  RemoveDirectoryW(dir.c_str());  // stays if the person keeps files of their own in it
  for (const std::wstring& s : r.shortcuts) DeleteFileW(s.c_str());
  if (!r.test && !r.id.empty()) RegDeleteTreeW(HKEY_CURRENT_USER, uninstallKey(r.id).c_str());
  say(L"uninstalled: " + r.name);
  if (!opt.silent)
    MessageBoxW(nullptr, (r.name + T(L" をアンインストールしました。", L" was uninstalled.")).c_str(), r.name.c_str(), MB_OK | MB_ICONINFORMATION);
  // The last step, a moment after both programs have ended: whatever could not be deleted while
  // they ran. uninstall.exe, the folder (only if it is empty by then) and this copy itself.
  startProcess(L"cmd.exe /s /c \"ping -n 3 127.0.0.1 >nul & del /f /q \"" + dir + L"\\uninstall.exe\" 2>nul & rmdir \"" + dir +
                   L"\" 2>nul & del /f /q \"" + ownPath() + L"\"\"",
               true);
  return 0;
}

int uninstall(const Options& opt) {
  const std::wstring self = ownPath(), dir = parentOf(self);
  Record r;
  if (!readRecord(dir, r)) {
    if (!opt.silent)
      MessageBoxW(nullptr, T(L"このファイルは、インストールされたゲームのフォルダーの中で使います。", L"This file belongs in the folder of an installed game."),
                  L"Setup", MB_OK | MB_ICONINFORMATION);
    return 1;
  }
  if (!opt.silent) {
    const std::wstring ask = r.name + T(L" をアンインストールしますか？\n\nセーブデータなど、ゲームが別の場所に保存したものは残ります。",
                                        L": uninstall it?\n\nThings the game saved elsewhere are kept.");
    if (MessageBoxW(nullptr, ask.c_str(), r.name.c_str(), MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return 2;
  }
  // a running program cannot delete its own file: a copy in the temp folder does the work
  wchar_t temp[MAX_PATH];
  GetTempPathW(MAX_PATH, temp);
  const std::wstring copy = std::wstring(temp) + L"devibe_uninstall_" + std::to_wstring(GetCurrentProcessId()) + L".exe";
  if (!CopyFileW(self.c_str(), copy.c_str(), FALSE)) return 1;
  HANDLE child = nullptr;
  const std::wstring cmd = L"\"" + copy + L"\" \"/CLEANUP=" + dir + L"\"" + (opt.silent ? L" /S" : L"") + (opt.wait ? L" /WAIT" : L"");
  if (!startProcess(cmd, false, &child)) return 1;
  DWORD code = 0;
  if (opt.wait) {
    WaitForSingleObject(child, 120000);
    GetExitCodeProcess(child, &code);
  }
  CloseHandle(child);
  return static_cast<int>(code);
}

// ---------------------------------------------------------------- the window

enum : int { kIdPath = 101, kIdBrowse, kIdDesktop, kIdInstall, kIdCancel, kIdProgress, kIdStatus, kIdRun, kIdPathLabel, kIdSpace };
constexpr UINT kMsgProgress = WM_APP + 1, kMsgDone = WM_APP + 2;
enum class Page { Options, Installing, Done, Failed };

struct Ui {
  HWND window = nullptr;
  HFONT font = nullptr, titleFont = nullptr;
  HICON icon = nullptr;
  int dpi = 96;
  Page page = Page::Options;
  Info info;
  Payload payload;
  Reader* self = nullptr;
  std::wstring installedDir, error;
  std::atomic<bool> cancel{false};
  std::thread worker;
  bool noDesktop = false, test = false;
  int px(int v) const { return MulDiv(v, dpi, 96); }
};
Ui* g_ui = nullptr;

HWND addControl(Ui& ui, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id) {
  const HWND c = CreateWindowExW(0, cls, text, WS_CHILD | style, ui.px(x), ui.px(y), ui.px(w), ui.px(h), ui.window,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
  SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(ui.font), TRUE);
  return c;
}

void showPage(Ui& ui, Page page) {
  ui.page = page;
  auto show = [&](int id, bool on) { ShowWindow(GetDlgItem(ui.window, id), on ? SW_SHOW : SW_HIDE); };
  const bool options = page == Page::Options, installing = page == Page::Installing, done = page == Page::Done, failed = page == Page::Failed;
  for (int id : {kIdPathLabel, kIdPath, kIdBrowse, kIdDesktop, kIdSpace}) show(id, options);
  show(kIdProgress, installing);
  show(kIdStatus, installing || done || failed);
  show(kIdRun, done);
  show(kIdInstall, options || done || failed);
  show(kIdCancel, options || installing);
  SetDlgItemTextW(ui.window, kIdInstall, options ? T(L"インストール", L"Install") : done ? T(L"完了", L"Finish") : T(L"閉じる", L"Close"));
  // the one button left sits at the right edge, where the eye expects it
  if (options) SetWindowPos(GetDlgItem(ui.window, kIdInstall), nullptr, ui.px(332), ui.px(296), ui.px(108), ui.px(30), SWP_NOZORDER);
  else SetWindowPos(GetDlgItem(ui.window, kIdInstall), nullptr, ui.px(444), ui.px(296), ui.px(108), ui.px(30), SWP_NOZORDER);
  if (done) {
    SetDlgItemTextW(ui.window, kIdStatus, (ui.info.name + T(L" をインストールしました。\nスタートメニューから起動できます。", L" is installed.\nStart it from the Start menu.")).c_str());
    SendDlgItemMessageW(ui.window, kIdRun, BM_SETCHECK, BST_CHECKED, 0);
  }
  if (failed) SetDlgItemTextW(ui.window, kIdStatus, ui.error.c_str());
  InvalidateRect(ui.window, nullptr, TRUE);
}

void browse(Ui& ui) {
  IFileOpenDialog* dialog = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return;
  DWORD flags = 0;
  dialog->GetOptions(&flags);
  dialog->SetOptions(flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
  dialog->SetTitle(T(L"インストール先のフォルダー", L"Install folder"));
  if (SUCCEEDED(dialog->Show(ui.window))) {
    IShellItem* item = nullptr;
    if (SUCCEEDED(dialog->GetResult(&item))) {
      PWSTR path = nullptr;
      if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
        // a folder for this game inside the chosen one (never unpack straight into Documents or C:\)
        std::wstring chosen = path;
        while (!chosen.empty() && chosen.back() == L'\\') chosen.pop_back();
        const std::size_t slash = chosen.find_last_of(L'\\');
        if (slash == std::wstring::npos || _wcsicmp(chosen.c_str() + slash + 1, ui.info.installDir.c_str()) != 0) chosen += L"\\" + ui.info.installDir;
        SetDlgItemTextW(ui.window, kIdPath, chosen.c_str());
        CoTaskMemFree(path);
      }
      item->Release();
    }
  }
  dialog->Release();
}

void startInstall(Ui& ui) {
  wchar_t path[1024];
  GetDlgItemTextW(ui.window, kIdPath, path, 1024);
  std::wstring dir = path;
  while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L' ')) dir.pop_back();
  if (dir.size() < 4 || dir[1] != L':') {
    MessageBoxW(ui.window, T(L"インストール先を C:\\Games\\MyGame のような形で入れてください。", L"Please enter a folder like C:\\Games\\MyGame."),
                ui.info.name.c_str(), MB_OK | MB_ICONINFORMATION);
    return;
  }
  InstallRequest req;
  req.dir = dir;
  req.desktopShortcut = !ui.noDesktop && SendDlgItemMessageW(ui.window, kIdDesktop, BM_GETCHECK, 0, 0) == BST_CHECKED;
  req.test = ui.test;
  ui.installedDir = dir;
  ui.cancel = false;
  showPage(ui, Page::Installing);
  SetDlgItemTextW(ui.window, kIdStatus, T(L"準備しています…", L"Preparing..."));
  ui.worker = std::thread([&ui, req] {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const std::wstring error = install(*ui.self, ui.payload, ui.info, req, ui.cancel,
                                       [](int permille, const std::wstring& file, void* user) {
                                         PostMessageW(static_cast<Ui*>(user)->window, kMsgProgress, static_cast<WPARAM>(permille),
                                                      reinterpret_cast<LPARAM>(new std::wstring(file)));
                                       },
                                       &ui);
    CoUninitialize();
    PostMessageW(ui.window, kMsgDone, 0, reinterpret_cast<LPARAM>(new std::wstring(error)));
  });
}

// The top of the window: the game's icon, its name, version and maker.
void paintHeader(const Ui& ui, HWND hwnd, HDC dc) {
  SetBkMode(dc, TRANSPARENT);
  if (ui.icon) DrawIconEx(dc, ui.px(28), ui.px(24), ui.icon, ui.px(48), ui.px(48), 0, nullptr, DI_NORMAL);
  const int textX = ui.icon ? ui.px(92) : ui.px(28);
  RECT client;
  GetClientRect(hwnd, &client);
  HGDIOBJ old = SelectObject(dc, ui.titleFont);
  SetTextColor(dc, RGB(24, 24, 24));
  RECT title{textX, ui.px(22), client.right - ui.px(24), ui.px(56)};
  DrawTextW(dc, ui.info.name.c_str(), -1, &title, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
  SelectObject(dc, ui.font);
  SetTextColor(dc, RGB(96, 96, 96));
  std::wstring sub = std::wstring(T(L"バージョン ", L"Version ")) + ui.info.version;
  if (!ui.info.publisher.empty()) sub += L"   " + ui.info.publisher;
  RECT subRect{textX, ui.px(56), client.right - ui.px(24), ui.px(80)};
  DrawTextW(dc, sub.c_str(), -1, &subRect, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
  SelectObject(dc, old);
}

// The window drawn into a .bmp file without ever being shown (/SHOT=). Lets the engine's checks
// look at the installer's screen while the person at the PC sees nothing.
bool saveShot(HWND hwnd, const std::wstring& file) {
  RECT rc, whole;
  GetClientRect(hwnd, &rc);
  GetWindowRect(hwnd, &whole);
  POINT origin{0, 0};
  ClientToScreen(hwnd, &origin);
  const int w = rc.right, h = rc.bottom;
  const HDC screen = GetDC(nullptr);
  const HDC dc = CreateCompatibleDC(screen);
  ReleaseDC(nullptr, screen);
  BITMAPINFO bi{};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = w;
  bi.bmiHeader.biHeight = h;  // bottom row first, as .bmp files are
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  void* bits = nullptr;
  const HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (!bitmap) return false;
  const HGDIOBJ old = SelectObject(dc, bitmap);
  // the whole window is printed (title bar too, or the controls land in the wrong place) and
  // shifted so that only the inside falls on the picture
  SetViewportOrgEx(dc, whole.left - origin.x, whole.top - origin.y, nullptr);
  SendMessageW(hwnd, WM_PRINT, reinterpret_cast<WPARAM>(dc), PRF_NONCLIENT | PRF_CLIENT | PRF_CHILDREN | PRF_ERASEBKGND);
  SetViewportOrgEx(dc, 0, 0, nullptr);
  GdiFlush();
  BITMAPFILEHEADER header{};
  header.bfType = 0x4D42;
  header.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
  const DWORD pixels = static_cast<DWORD>(w) * static_cast<DWORD>(h) * 4;
  header.bfSize = header.bfOffBits + pixels;
  const HANDLE out = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  bool ok = out != INVALID_HANDLE_VALUE;
  DWORD done = 0;
  ok = ok && WriteFile(out, &header, sizeof(header), &done, nullptr);
  ok = ok && WriteFile(out, &bi.bmiHeader, sizeof(BITMAPINFOHEADER), &done, nullptr);
  ok = ok && WriteFile(out, bits, pixels, &done, nullptr);
  if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
  SelectObject(dc, old);
  DeleteObject(bitmap);
  DeleteDC(dc);
  return ok;
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  Ui& ui = *g_ui;
  switch (msg) {
    case WM_PRINTCLIENT:
      paintHeader(ui, hwnd, reinterpret_cast<HDC>(wp));
      return 0;
    case WM_COMMAND:
      switch (LOWORD(wp)) {
        case kIdBrowse: browse(ui); return 0;
        case kIdInstall:
          if (ui.page == Page::Options) {
            startInstall(ui);
          } else {
            if (ui.page == Page::Done && SendDlgItemMessageW(hwnd, kIdRun, BM_GETCHECK, 0, 0) == BST_CHECKED)
              ShellExecuteW(nullptr, L"open", (ui.installedDir + L"\\" + ui.info.executable).c_str(), nullptr, ui.installedDir.c_str(), SW_SHOWNORMAL);
            DestroyWindow(hwnd);
          }
          return 0;
        case kIdCancel:
          SendMessageW(hwnd, WM_CLOSE, 0, 0);
          return 0;
      }
      break;
    case kMsgProgress: {
      std::wstring* file = reinterpret_cast<std::wstring*>(lp);
      SendDlgItemMessageW(hwnd, kIdProgress, PBM_SETPOS, wp, 0);
      if (file && !file->empty()) SetDlgItemTextW(hwnd, kIdStatus, (std::wstring(T(L"コピーしています: ", L"Copying: ")) + *file).c_str());
      delete file;
      return 0;
    }
    case kMsgDone: {
      std::wstring* error = reinterpret_cast<std::wstring*>(lp);
      if (ui.worker.joinable()) ui.worker.join();
      ui.error = error ? *error : std::wstring();
      delete error;
      showPage(ui, ui.error.empty() ? Page::Done : Page::Failed);
      return 0;
    }
    case WM_CLOSE:
      if (ui.page == Page::Installing) {
        if (MessageBoxW(hwnd, T(L"インストールをやめますか？", L"Stop installing?"), ui.info.name.c_str(), MB_YESNO | MB_ICONQUESTION) == IDYES) ui.cancel = true;
        return 0;  // the window closes (or shows what happened) when the copying has stopped
      }
      DestroyWindow(hwnd);
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
      // check boxes and texts sit on the white part
      SetBkMode(reinterpret_cast<HDC>(wp), TRANSPARENT);
      return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
    }
    case WM_ERASEBKGND: {
      RECT r;
      GetClientRect(hwnd, &r);
      const HDC dc = reinterpret_cast<HDC>(wp);
      RECT bottom = r;
      bottom.top = r.bottom - ui.px(58);  // the strip with the buttons
      r.bottom = bottom.top;
      FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
      FillRect(dc, &bottom, GetSysColorBrush(COLOR_BTNFACE));
      return 1;
    }
    case WM_PAINT: {
      PAINTSTRUCT ps;
      const HDC dc = BeginPaint(hwnd, &ps);
      paintHeader(ui, hwnd, dc);
      EndPaint(hwnd, &ps);
      return 0;
    }
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

int runWindow(Reader& self, const Payload& payload, const Info& info, const Options& opt) {
  Ui ui;
  g_ui = &ui;
  ui.self = &self;
  ui.payload = payload;
  ui.info = info;
  ui.noDesktop = opt.noDesktop;
  ui.test = opt.test;

  INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&icc);
  const HINSTANCE instance = GetModuleHandleW(nullptr);
  const HDC screen = GetDC(nullptr);
  ui.dpi = GetDeviceCaps(screen, LOGPIXELSY);
  ReleaseDC(nullptr, screen);
  ui.icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, ui.px(48), ui.px(48), LR_DEFAULTCOLOR));
  NONCLIENTMETRICSW metrics{};
  metrics.cbSize = sizeof(metrics);
  SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
  ui.font = CreateFontIndirectW(&metrics.lfMessageFont);
  LOGFONTW big = metrics.lfMessageFont;
  big.lfHeight = big.lfHeight * 17 / 10;
  big.lfWeight = FW_SEMIBOLD;
  ui.titleFont = CreateFontIndirectW(&big);

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = windowProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = ui.icon;
  wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
  wc.lpszClassName = L"DevibeSetupWindow";
  RegisterClassExW(&wc);

  const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  RECT rect{0, 0, ui.px(580), ui.px(340)};
  AdjustWindowRectEx(&rect, style, FALSE, 0);
  const int w = rect.right - rect.left, h = rect.bottom - rect.top;
  const std::wstring caption = info.name + T(L" のセットアップ", L" Setup");
  ui.window = CreateWindowExW(0, wc.lpszClassName, caption.c_str(), style, (GetSystemMetrics(SM_CXSCREEN) - w) / 2,
                              (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, nullptr, nullptr, instance, nullptr);
  if (!ui.window) return 1;

  // ---- the first page: where to install ----
  addControl(ui, L"STATIC", T(L"インストール先", L"Install to"), 0, 28, 104, 300, 20, kIdPathLabel);
  const HWND path = addControl(ui, L"EDIT", defaultInstallDir(info).c_str(), WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 28, 126, 424, 26, kIdPath);
  SendMessageW(path, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(ui.px(4), ui.px(4)));
  addControl(ui, L"BUTTON", T(L"参照…", L"Browse..."), WS_TABSTOP, 460, 125, 92, 28, kIdBrowse);
  const HWND desktop = addControl(ui, L"BUTTON", T(L"デスクトップにショートカットを作る", L"Create a desktop shortcut"), WS_TABSTOP | BS_AUTOCHECKBOX, 28, 170, 400, 22, kIdDesktop);
  SendMessageW(desktop, BM_SETCHECK, opt.noDesktop ? BST_UNCHECKED : BST_CHECKED, 0);
  wchar_t space[160];
  swprintf(space, 160, T(L"必要な空き容量: %.1f MB　　管理者の許可は要りません（このユーザーにだけ入ります）", L"Space needed: %.1f MB.  No administrator rights needed (installs for this user)."),
           static_cast<double>(info.bytes) / (1024.0 * 1024.0));
  addControl(ui, L"STATIC", space, 0, 28, 206, 524, 40, kIdSpace);
  // ---- installing / done ----
  const HWND progress = addControl(ui, PROGRESS_CLASSW, L"", 0, 28, 132, 524, 18, kIdProgress);
  SendMessageW(progress, PBM_SETRANGE32, 0, 1000);
  addControl(ui, L"STATIC", L"", SS_NOPREFIX | SS_PATHELLIPSIS, 28, 164, 524, 48, kIdStatus);
  addControl(ui, L"BUTTON", T(L"いますぐ起動する", L"Start the game now"), WS_TABSTOP | BS_AUTOCHECKBOX, 28, 222, 400, 22, kIdRun);
  // ---- the buttons ----
  addControl(ui, L"BUTTON", T(L"インストール", L"Install"), WS_TABSTOP | BS_DEFPUSHBUTTON, 332, 296, 108, 30, kIdInstall);
  addControl(ui, L"BUTTON", T(L"キャンセル", L"Cancel"), WS_TABSTOP, 448, 296, 104, 30, kIdCancel);
  showPage(ui, Page::Options);

  if (!opt.shot.empty()) {  // a picture of one page, the window never shows
    if (opt.page == 1) {
      showPage(ui, Page::Installing);
      SendMessageW(progress, PBM_SETPOS, 620, 0);
      SetDlgItemTextW(ui.window, kIdStatus, (std::wstring(T(L"コピーしています: ", L"Copying: ")) + L"data\\scenes\\main.scene.json").c_str());
    } else if (opt.page == 2) {
      ui.installedDir = defaultInstallDir(info);
      showPage(ui, Page::Done);
    }
    const bool saved = saveShot(ui.window, opt.shot);
    DestroyWindow(ui.window);
    return saved ? 0 : 1;
  }

  ShowWindow(ui.window, SW_SHOWNORMAL);
  UpdateWindow(ui.window);
  SetFocus(GetDlgItem(ui.window, kIdInstall));
  MSG m;
  while (GetMessageW(&m, nullptr, 0, 0) > 0) {
    if (IsDialogMessageW(ui.window, &m)) continue;  // Tab and Enter move between the controls
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
  ui.cancel = true;
  if (ui.worker.joinable()) ui.worker.join();
  DeleteObject(ui.font);
  DeleteObject(ui.titleFont);
  return ui.page == Page::Done ? 0 : 1;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  g_japanese = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_JAPANESE;
  const Options opt = parseOptions();
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (!opt.cleanup.empty()) return cleanup(opt);

  Reader self(ownPath());
  const Payload payload = self.ok() ? findPayload(self) : Payload{};
  if (!payload.present) return uninstall(opt);  // no game at our end: we are uninstall.exe

  std::string json(static_cast<std::size_t>(payload.infoSize), '\0');
  self.read(payload.infoOffset, json.data(), json.size());
  Info info;
  info.name = wide(jsonValue(json, "name"));
  info.version = wide(jsonValue(json, "version"));
  info.publisher = wide(jsonValue(json, "publisher"));
  info.executable = wide(jsonValue(json, "executable"));
  info.folder = wide(jsonValue(json, "folder"));
  info.installDir = wide(jsonValue(json, "installDir"));
  info.id = wide(jsonValue(json, "id"));
  info.bytes = std::strtoull(jsonValue(json, "bytes").c_str(), nullptr, 10);
  if (info.name.empty() || info.executable.empty() || info.folder.empty() || info.installDir.empty() || info.id.empty()) {
    if (!opt.silent) MessageBoxW(nullptr, T(L"このセットアップファイルは壊れています。", L"This setup file is damaged."), L"Setup", MB_OK | MB_ICONERROR);
    return 1;
  }

  if (!opt.silent || !opt.shot.empty()) return runWindow(self, payload, info, opt);

  InstallRequest req;
  req.dir = opt.dir.empty() ? defaultInstallDir(info) : opt.dir;
  req.desktopShortcut = !opt.noDesktop;
  req.test = opt.test;
  std::atomic<bool> cancel{false};
  const std::wstring error = install(self, payload, info, req, cancel, nullptr, nullptr);
  say(error.empty() ? L"installed: " + req.dir : L"failed: " + error);
  return error.empty() ? 0 : 1;
}
