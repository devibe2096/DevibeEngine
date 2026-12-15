#include "devibe/packaging/exe_resources.h"

#include <cstring>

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

namespace {

std::u16string utf16(const std::string& utf8) {
  std::u16string out;
  for (std::size_t i = 0; i < utf8.size();) {
    const unsigned char c = static_cast<unsigned char>(utf8[i]);
    char32_t cp = 0xFFFD;
    std::size_t len = 1;
    if (c < 0x80) cp = c;
    else if ((c >> 5) == 0x6 && i + 1 < utf8.size()) cp = c & 0x1F, len = 2;
    else if ((c >> 4) == 0xE && i + 2 < utf8.size()) cp = c & 0x0F, len = 3;
    else if ((c >> 3) == 0x1E && i + 3 < utf8.size()) cp = c & 0x07, len = 4;
    for (std::size_t k = 1; k < len; ++k) cp = (cp << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3F);
    i += len;
    if (cp >= 0x10000) {
      cp -= 0x10000;
      out.push_back(static_cast<char16_t>(0xD800 + (cp >> 10)));
      out.push_back(static_cast<char16_t>(0xDC00 + (cp & 0x3FF)));
    } else {
      out.push_back(static_cast<char16_t>(cp));
    }
  }
  return out;
}

void put16(std::vector<std::uint8_t>& v, std::uint32_t x) {
  v.push_back(static_cast<std::uint8_t>(x & 0xFF));
  v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
}
void put32(std::vector<std::uint8_t>& v, std::uint32_t x) {
  put16(v, x & 0xFFFF);
  put16(v, x >> 16);
}
void pad4(std::vector<std::uint8_t>& v) {
  while (v.size() % 4) v.push_back(0);
}
void putText(std::vector<std::uint8_t>& v, const std::u16string& s) {
  for (char16_t c : s) put16(v, c);
  put16(v, 0);
}

// One block of a version resource: length, value length, type, key, value, children.
// Returns where its length word is, to be filled in by endBlock.
std::size_t beginBlock(std::vector<std::uint8_t>& v, const std::u16string& key, bool text, std::uint32_t valueLength) {
  pad4(v);
  const std::size_t at = v.size();
  put16(v, 0);
  put16(v, valueLength);
  put16(v, text ? 1 : 0);
  putText(v, key);
  pad4(v);
  return at;
}
void endBlock(std::vector<std::uint8_t>& v, std::size_t at) {
  const std::size_t len = v.size() - at;
  v[at] = static_cast<std::uint8_t>(len & 0xFF);
  v[at + 1] = static_cast<std::uint8_t>((len >> 8) & 0xFF);
}

}  // namespace

std::vector<std::uint8_t> buildVersionResource(const ExeInfo& info) {
  std::vector<std::uint8_t> v;
  const auto& n = info.versionNumbers;
  const std::size_t root = beginBlock(v, u"VS_VERSION_INFO", false, 52);
  put32(v, 0xFEEF04BD);  // VS_FIXEDFILEINFO
  put32(v, 0x00010000);
  put32(v, (static_cast<std::uint32_t>(n[0]) << 16) | n[1]);  // file version
  put32(v, (static_cast<std::uint32_t>(n[2]) << 16) | n[3]);
  put32(v, (static_cast<std::uint32_t>(n[0]) << 16) | n[1]);  // product version
  put32(v, (static_cast<std::uint32_t>(n[2]) << 16) | n[3]);
  put32(v, 0x3F);     // which flags mean something
  put32(v, 0);        // flags: a normal release
  put32(v, 0x40004);  // Windows NT, 32-bit API
  put32(v, 1);        // an application
  put32(v, 0);
  put32(v, 0);
  put32(v, 0);

  const std::size_t strings = beginBlock(v, u"StringFileInfo", true, 0);
  const std::size_t table = beginBlock(v, u"040904B0", true, 0);  // language U.S. English, Unicode (read everywhere)
  auto add = [&](const char16_t* key, const std::string& value) {
    const std::u16string text = utf16(value);
    const std::size_t b = beginBlock(v, key, true, static_cast<std::uint32_t>(text.size() + 1));
    putText(v, text);
    endBlock(v, b);
  };
  add(u"CompanyName", info.companyName);
  add(u"FileDescription", info.fileDescription.empty() ? info.productName : info.fileDescription);
  add(u"FileVersion", info.version);
  add(u"InternalName", info.productName);
  add(u"LegalCopyright", info.copyright);
  add(u"OriginalFilename", info.originalFilename);
  add(u"ProductName", info.productName);
  add(u"ProductVersion", info.version);
  endBlock(v, table);
  endBlock(v, strings);

  const std::size_t var = beginBlock(v, u"VarFileInfo", true, 0);
  const std::size_t translation = beginBlock(v, u"Translation", false, 4);
  put16(v, 0x0409);
  put16(v, 0x04B0);
  endBlock(v, translation);
  endBlock(v, var);
  endBlock(v, root);
  return v;
}

#ifdef _WIN32

namespace {

// The resource types as wide names (the RT_ macros follow the UNICODE setting, which is off here).
const LPCWSTR kIcon = MAKEINTRESOURCEW(3), kGroupIcon = MAKEINTRESOURCEW(14), kVersion = MAKEINTRESOURCEW(16);

std::string winError(const char* what) {
  return std::string(what) + "（Windows エラー " + std::to_string(GetLastError()) + "）";
}

struct ResourceId {
  bool isName = false;
  WORD id = 0;
  std::wstring name;
  LPCWSTR ptr() const { return isName ? name.c_str() : MAKEINTRESOURCEW(id); }
};
struct Existing {
  LPCWSTR type;
  ResourceId name;
  WORD language;
};

BOOL CALLBACK onLanguage(HMODULE, LPCWSTR, LPCWSTR, WORD language, LONG_PTR param) {
  static_cast<std::vector<WORD>*>(reinterpret_cast<void*>(param))->push_back(language);
  return TRUE;
}
BOOL CALLBACK onName(HMODULE, LPCWSTR, LPWSTR name, LONG_PTR param) {
  ResourceId r;
  if (IS_INTRESOURCE(name)) r.id = static_cast<WORD>(reinterpret_cast<ULONG_PTR>(name));
  else r.isName = true, r.name = name;
  static_cast<std::vector<ResourceId>*>(reinterpret_cast<void*>(param))->push_back(std::move(r));
  return TRUE;
}

// Every resource of one type that is in the file now (so it can be taken out before ours goes in:
// a second icon in another language would otherwise stay and might be the one that gets shown).
void listExisting(HMODULE module, LPCWSTR type, std::vector<Existing>& out) {
  std::vector<ResourceId> names;
  EnumResourceNamesW(module, type, onName, reinterpret_cast<LONG_PTR>(&names));
  for (const ResourceId& n : names) {
    std::vector<WORD> languages;
    EnumResourceLanguagesW(module, type, n.ptr(), onLanguage, reinterpret_cast<LONG_PTR>(&languages));
    for (WORD l : languages) out.push_back({type, n, l});
  }
}

}  // namespace

bool patchExecutable(const std::filesystem::path& exe, const std::vector<IconImage>& icon, const ExeInfo& info, std::string* error) {
  auto fail = [&](const std::string& why) {
    if (error) *error = why;
    return false;
  };
  std::vector<Existing> old;
  {
    HMODULE module = LoadLibraryExW(exe.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!module) return fail(winError("実行ファイルを開けません"));
    if (!icon.empty()) {
      listExisting(module, kGroupIcon, old);
      listExisting(module, kIcon, old);
    }
    listExisting(module, kVersion, old);
    FreeLibrary(module);
  }

  HANDLE update = BeginUpdateResourceW(exe.c_str(), FALSE);
  if (!update) return fail(winError("実行ファイルを書き換えられません"));
  bool ok = true;
  for (const Existing& e : old) ok = ok && UpdateResourceW(update, e.type, e.name.ptr(), e.language, nullptr, 0);

  const WORD neutral = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);
  if (!icon.empty()) {
    std::vector<std::uint8_t> group;
    put16(group, 0);
    put16(group, 1);
    put16(group, static_cast<std::uint32_t>(icon.size()));
    WORD id = 1;
    for (const IconImage& i : icon) {
      ok = ok && UpdateResourceW(update, kIcon, MAKEINTRESOURCEW(id), neutral, const_cast<std::uint8_t*>(i.data.data()),
                                 static_cast<DWORD>(i.data.size()));
      group.push_back(static_cast<std::uint8_t>(i.size >= 256 ? 0 : i.size));
      group.push_back(static_cast<std::uint8_t>(i.size >= 256 ? 0 : i.size));
      group.push_back(0);
      group.push_back(0);
      put16(group, 1);
      put16(group, 32);
      put32(group, static_cast<std::uint32_t>(i.data.size()));
      put16(group, id);
      ++id;
    }
    // "1" is what Explorer shows; "GLFW_ICON" is what the window library looks for (title bar, task bar)
    ok = ok && UpdateResourceW(update, kGroupIcon, MAKEINTRESOURCEW(1), neutral, group.data(), static_cast<DWORD>(group.size()));
    ok = ok && UpdateResourceW(update, kGroupIcon, L"GLFW_ICON", neutral, group.data(), static_cast<DWORD>(group.size()));
  }
  std::vector<std::uint8_t> version = buildVersionResource(info);
  ok = ok && UpdateResourceW(update, kVersion, MAKEINTRESOURCEW(1), MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), version.data(),
                             static_cast<DWORD>(version.size()));
  if (!ok) {
    const std::string why = winError("アイコンとバージョン情報を書き込めません");
    EndUpdateResourceW(update, TRUE);  // throw the changes away
    return fail(why);
  }
  if (!EndUpdateResourceW(update, FALSE)) return fail(winError("実行ファイルに保存できません"));
  return true;
}

bool readVersionString(const std::filesystem::path& exe, const std::string& name, std::string& out) {
  out.clear();
  DWORD handle = 0;
  const DWORD size = GetFileVersionInfoSizeW(exe.c_str(), &handle);
  if (!size) return false;
  std::vector<std::uint8_t> data(size);
  if (!GetFileVersionInfoW(exe.c_str(), 0, size, data.data())) return false;
  const std::u16string key = u"\\StringFileInfo\\040904B0\\" + utf16(name);
  void* value = nullptr;
  UINT length = 0;
  if (!VerQueryValueW(data.data(), reinterpret_cast<LPCWSTR>(key.c_str()), &value, &length) || !value) return false;
  const wchar_t* text = static_cast<const wchar_t*>(value);
  const int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
  if (n <= 0) return false;
  out.resize(static_cast<std::size_t>(n - 1));
  if (n > 1) WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), n, nullptr, nullptr);
  return true;
}

int iconImageCount(const std::filesystem::path& exe) {
  HMODULE module = LoadLibraryExW(exe.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
  if (!module) return 0;
  int count = 0;
  if (HRSRC found = FindResourceW(module, MAKEINTRESOURCEW(1), kGroupIcon)) {
    if (HGLOBAL loaded = LoadResource(module, found)) {
      const auto* p = static_cast<const std::uint8_t*>(LockResource(loaded));
      if (p && SizeofResource(module, found) >= 6) count = p[4] | (p[5] << 8);
    }
  }
  FreeLibrary(module);
  return count;
}

#else

bool patchExecutable(const std::filesystem::path&, const std::vector<IconImage>&, const ExeInfo&, std::string* error) {
  if (error) *error = "exe への書き込みは Windows でだけできます";
  return false;
}
bool readVersionString(const std::filesystem::path&, const std::string&, std::string& out) {
  out.clear();
  return false;
}
int iconImageCount(const std::filesystem::path&) { return 0; }

#endif

}  // namespace devibe::packaging
