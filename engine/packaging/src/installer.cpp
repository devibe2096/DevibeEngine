#define _CRT_SECURE_NO_WARNINGS
#include "devibe/packaging/installer.h"

#include <cstring>
#include <fstream>

#include <nlohmann/json.hpp>

namespace devibe::packaging {

namespace fs = std::filesystem;

namespace {
void put64(std::string& s, std::uint64_t v) {
  for (int i = 0; i < 8; ++i) s.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
}
std::uint64_t get64(const char* p) {
  std::uint64_t v = 0;
  for (int i = 7; i >= 0; --i) v = (v << 8) | static_cast<unsigned char>(p[i]);
  return v;
}
}  // namespace

std::string installerInfoJson(const PackageSettings& s, const std::string& zipFolder, std::uintmax_t installedBytes) {
  nlohmann::json j;
  j["name"] = s.appName;
  j["version"] = s.version;
  j["publisher"] = s.company;
  j["executable"] = s.exeName + ".exe";
  j["folder"] = zipFolder;
  j["installDir"] = safeFileName(s.exeName);  // under %LOCALAPPDATA%\Programs
  // one id per game (not per version), so a newer Setup.exe updates the same entry in "installed apps"
  j["id"] = "DevibeGame." + safeFileName(s.company.empty() ? std::string("Game") : s.company) + "." + safeFileName(s.exeName);
  j["bytes"] = installedBytes;
  return j.dump();
}

bool buildInstaller(const fs::path& stub, const fs::path& zip, const fs::path& out, const std::string& infoJson,
                    const std::vector<IconImage>& icon, const ExeInfo& exeInfo, std::string* error) {
  auto fail = [&](const std::string& why) {
    if (error) *error = why;
    return false;
  };
  std::error_code ec;
  if (!fs::is_regular_file(stub, ec)) return fail("インストーラーの土台（" + std::string(kSetupStubName) + "）がありません: " + pathToUtf8(stub));
  fs::create_directories(out.parent_path(), ec);
  fs::copy_file(stub, out, fs::copy_options::overwrite_existing, ec);
  if (ec) return fail("インストーラーを作れません: " + pathToUtf8(out));
  fs::permissions(out, fs::perms::owner_write, fs::perm_options::add, ec);

  std::string patchError;
  if (!patchExecutable(out, icon, exeInfo, &patchError)) return fail("インストーラーの" + patchError);

  const std::uint64_t stubSize = fs::file_size(out, ec);
  if (ec) return fail("インストーラーを読めません");
  std::ifstream in(zip, std::ios::binary);
  std::ofstream o(out, std::ios::binary | std::ios::app);
  if (!in || !o) return fail("インストーラーに中身を足せません");
  o.write(infoJson.data(), static_cast<std::streamsize>(infoJson.size()));
  o << in.rdbuf();
  std::string footer(kInstallerMagic, sizeof(kInstallerMagic));
  put64(footer, stubSize);
  put64(footer, infoJson.size());
  put64(footer, stubSize + infoJson.size());
  o.write(footer.data(), static_cast<std::streamsize>(footer.size()));
  o.flush();
  if (!o || in.bad()) return fail("インストーラーに書き込めません（ディスクの空きを確かめてください）");
  return true;
}

bool readInstallerFooter(const fs::path& setupExe, InstallerFooter& out) {
  std::ifstream f(setupExe, std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  const std::streamoff size = f.tellg();
  if (size < static_cast<std::streamoff>(kInstallerFooterSize)) return false;
  char buf[kInstallerFooterSize];
  f.seekg(size - static_cast<std::streamoff>(kInstallerFooterSize));
  f.read(buf, sizeof(buf));
  if (!f || std::memcmp(buf, kInstallerMagic, sizeof(kInstallerMagic)) != 0) return false;
  out.infoOffset = get64(buf + 8);
  out.infoSize = get64(buf + 16);
  out.zipOffset = get64(buf + 24);
  return out.infoOffset + out.infoSize == out.zipOffset && out.zipOffset < static_cast<std::uint64_t>(size);
}

}  // namespace devibe::packaging
