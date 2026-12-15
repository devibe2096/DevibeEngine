#define _CRT_SECURE_NO_WARNINGS
#include "devibe/packaging/zip.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include <stb_image.h>  // stbi_zlib_decode_noheader_buffer (the code is in devibe_core's image_io.cpp)

// In stb_image_write.h (compiled in devibe_core): zlib-wrapped deflate, freed with free().
extern "C" unsigned char* stbi_zlib_compress(unsigned char* data, int data_len, int* out_len, int quality);

#include "devibe/packaging/settings.h"

namespace devibe::packaging {

namespace fs = std::filesystem;

namespace {

constexpr std::uint64_t kMax32 = 0xFFFFFFFFull;
// Bigger files are stored as they are (two passes over the file, never all in memory).
constexpr std::uintmax_t kDeflateLimit = 96ull * 1024 * 1024;

std::FILE* openFile(const fs::path& p, const wchar_t* mode) {
#ifdef _WIN32
  return _wfopen(p.c_str(), mode);
#else
  std::string m;
  for (const wchar_t* c = mode; *c; ++c) m.push_back(static_cast<char>(*c));
  return std::fopen(p.c_str(), m.c_str());
#endif
}

bool seekTo(std::FILE* f, std::uint64_t offset) {
#ifdef _WIN32
  return _fseeki64(f, static_cast<long long>(offset), SEEK_SET) == 0;
#else
  return fseeko(f, static_cast<off_t>(offset), SEEK_SET) == 0;
#endif
}

std::uint64_t fileSize(std::FILE* f) {
#ifdef _WIN32
  _fseeki64(f, 0, SEEK_END);
  const long long n = _ftelli64(f);
#else
  fseeko(f, 0, SEEK_END);
  const long long n = ftello(f);
#endif
  return n < 0 ? 0 : static_cast<std::uint64_t>(n);
}

void put16(std::vector<std::uint8_t>& v, std::uint32_t x) {
  v.push_back(static_cast<std::uint8_t>(x & 0xFF));
  v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
}
void put32(std::vector<std::uint8_t>& v, std::uint32_t x) {
  put16(v, x & 0xFFFF);
  put16(v, x >> 16);
}
std::uint32_t get16(const std::uint8_t* p) { return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8); }
std::uint32_t get32(const std::uint8_t* p) { return get16(p) | (get16(p + 2) << 16); }

// Already squeezed: deflating again only costs time.
bool alreadyCompressed(const std::string& name) {
  std::string ext;
  if (const auto dot = name.rfind('.'); dot != std::string::npos) ext = name.substr(dot);
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  for (const char* e : {".png", ".jpg", ".jpeg", ".ogg", ".mp3", ".flac", ".zip", ".7z", ".glb", ".mp4", ".webm", ".ktx2", ".webp"})
    if (ext == e) return true;
  return false;
}

void dosTimeOf(const fs::path& file, std::uint16_t& time, std::uint16_t& date) {
  std::time_t t = std::time(nullptr);
  std::error_code ec;
  if (!file.empty()) {
    const auto ft = fs::last_write_time(file, ec);
    if (!ec) {
      const auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
          ft - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
      t = std::chrono::system_clock::to_time_t(sys);
    }
  }
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &t);
#else
  localtime_r(&t, &local);
#endif
  const int year = std::clamp(local.tm_year + 1900, 1980, 2107);
  time = static_cast<std::uint16_t>((local.tm_hour << 11) | (local.tm_min << 5) | (local.tm_sec / 2));
  date = static_cast<std::uint16_t>(((year - 1980) << 9) | ((local.tm_mon + 1) << 5) | local.tm_mday);
}

}  // namespace

std::uint32_t crc32(const std::uint8_t* data, std::size_t size, std::uint32_t previous) {
  static const std::array<std::uint32_t, 256> table = [] {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256; ++i) {
      std::uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  std::uint32_t c = previous ^ 0xFFFFFFFFu;
  for (std::size_t i = 0; i < size; ++i) c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

// ---------------------------------------------------------------- writing

ZipWriter::ZipWriter(const fs::path& file) {
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  file_ = openFile(file, L"wb");
  if (!file_) error_ = "zip を作れません: " + pathToUtf8(file);
}

ZipWriter::~ZipWriter() {
  if (file_) std::fclose(file_);
}

bool ZipWriter::fail(const std::string& why) {
  if (error_.empty()) error_ = why;
  return false;
}

bool ZipWriter::write(const void* data, std::size_t size) {
  if (!file_) return false;
  if (size && std::fwrite(data, 1, size, file_) != size) return fail("zip に書き込めません（ディスクの空きを確かめてください）");
  offset_ += size;
  return true;
}

bool ZipWriter::begin(Entry& e) {
  if (finished_ || !file_) return fail("zip はもう閉じています");
  if (entries_.size() >= 65535) return fail("zip に入れられるのは 65535 ファイルまでです");
  if (offset_ > kMax32) return fail("zip が 4 GB を超えました");
  if (e.name.empty() || e.name.size() > 60000) return fail("zip の中の名前が不正です");
  e.offset = static_cast<std::uint32_t>(offset_);
  std::vector<std::uint8_t> h;
  put32(h, 0x04034b50);
  put16(h, 20);      // version needed
  put16(h, 0x0800);  // names are UTF-8
  put16(h, e.method);
  put16(h, e.dosTime);
  put16(h, e.dosDate);
  put32(h, e.crc);
  put32(h, e.compressed);
  put32(h, e.size);
  put16(h, static_cast<std::uint32_t>(e.name.size()));
  put16(h, 0);
  h.insert(h.end(), e.name.begin(), e.name.end());
  return write(h.data(), h.size());
}

bool ZipWriter::addData(const std::string& name, const std::vector<std::uint8_t>& data) {
  if (data.size() > kMax32) return fail("4 GB を超えるファイルは zip に入れられません: " + name);
  Entry e;
  e.name = name;
  dosTimeOf({}, e.dosTime, e.dosDate);
  e.size = static_cast<std::uint32_t>(data.size());
  e.crc = crc32(data.data(), data.size());
  const std::uint8_t* body = data.data();
  std::size_t bodySize = data.size();
  unsigned char* packed = nullptr;
  if (data.size() >= 64 && data.size() < 0x7FFFFFFFull && !alreadyCompressed(name)) {
    int packedLen = 0;
    packed = stbi_zlib_compress(const_cast<unsigned char*>(data.data()), static_cast<int>(data.size()), &packedLen, 8);
    // zlib wrapping = 2 bytes in front, 4 at the end; a zip wants the bare deflate stream between
    if (packed && packedLen > 6 && static_cast<std::size_t>(packedLen - 6) < data.size()) {
      e.method = 8;
      body = packed + 2;
      bodySize = static_cast<std::size_t>(packedLen - 6);
    }
  }
  e.compressed = static_cast<std::uint32_t>(bodySize);
  const bool ok = begin(e) && write(body, bodySize);
  if (packed) std::free(packed);
  if (!ok) return false;
  entries_.push_back(std::move(e));
  return true;
}

bool ZipWriter::addFile(const std::string& name, const fs::path& source) {
  std::error_code ec;
  const std::uintmax_t size = fs::file_size(source, ec);
  if (ec) return fail("読めません: " + pathToUtf8(source));
  if (size > kMax32) return fail("4 GB を超えるファイルは zip に入れられません: " + name);
  std::FILE* in = openFile(source, L"rb");
  if (!in) return fail("読めません: " + pathToUtf8(source));

  if (size <= kDeflateLimit) {
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    const std::size_t got = size ? std::fread(data.data(), 1, data.size(), in) : 0;
    std::fclose(in);
    if (got != data.size()) return fail("読めません: " + pathToUtf8(source));
    if (!addData(name, data)) return false;
    dosTimeOf(source, entries_.back().dosTime, entries_.back().dosDate);  // only in the list at the end; good enough
    return true;
  }

  // big file: stored. First pass for the CRC, second pass copies.
  Entry e;
  e.name = name;
  dosTimeOf(source, e.dosTime, e.dosDate);
  e.size = e.compressed = static_cast<std::uint32_t>(size);
  std::vector<std::uint8_t> buf(1 << 20);
  std::uint32_t crc = 0;
  for (std::size_t n; (n = std::fread(buf.data(), 1, buf.size(), in)) > 0;) crc = crc32(buf.data(), n, crc);
  e.crc = crc;
  bool ok = seekTo(in, 0) && begin(e);
  std::uint64_t copied = 0;
  for (std::size_t n; ok && (n = std::fread(buf.data(), 1, buf.size(), in)) > 0;) {
    ok = write(buf.data(), n);
    copied += n;
  }
  std::fclose(in);
  if (!ok) return false;
  if (copied != size) return fail("書き出しの途中でファイルが変わりました: " + pathToUtf8(source));
  entries_.push_back(std::move(e));
  return true;
}

bool ZipWriter::finish() {
  if (finished_) return error_.empty();
  if (!file_) return false;
  finished_ = true;
  const std::uint64_t start = offset_;
  for (const Entry& e : entries_) {
    std::vector<std::uint8_t> h;
    put32(h, 0x02014b50);
    put16(h, 20);  // made by: MS-DOS / FAT, 2.0
    put16(h, 20);
    put16(h, 0x0800);
    put16(h, e.method);
    put16(h, e.dosTime);
    put16(h, e.dosDate);
    put32(h, e.crc);
    put32(h, e.compressed);
    put32(h, e.size);
    put16(h, static_cast<std::uint32_t>(e.name.size()));
    put16(h, 0);  // extra
    put16(h, 0);  // comment
    put16(h, 0);  // disk
    put16(h, 0);  // internal attributes
    put32(h, 0);  // external attributes
    put32(h, e.offset);
    h.insert(h.end(), e.name.begin(), e.name.end());
    if (!write(h.data(), h.size())) break;
  }
  const std::uint64_t size = offset_ - start;
  if (error_.empty() && (start > kMax32 || size > kMax32)) fail("zip が 4 GB を超えました");
  if (error_.empty()) {
    std::vector<std::uint8_t> h;
    put32(h, 0x06054b50);
    put16(h, 0);
    put16(h, 0);
    put16(h, static_cast<std::uint32_t>(entries_.size()));
    put16(h, static_cast<std::uint32_t>(entries_.size()));
    put32(h, static_cast<std::uint32_t>(size));
    put32(h, static_cast<std::uint32_t>(start));
    put16(h, 0);
    write(h.data(), h.size());
  }
  if (std::fclose(file_) != 0) fail("zip を閉じられません（ディスクの空きを確かめてください）");
  file_ = nullptr;
  return error_.empty();
}

// ---------------------------------------------------------------- reading

bool readZipDirectory(const fs::path& file, std::vector<ZipEntry>& out, std::string* error, std::uint64_t baseOffset) {
  out.clear();
  auto fail = [&](const char* why) {
    if (error) *error = why;
    return false;
  };
  std::FILE* f = openFile(file, L"rb");
  if (!f) return fail("zip を開けません");
  const std::uint64_t size = fileSize(f);
  if (size < baseOffset + 22) {
    std::fclose(f);
    return fail("zip ではありません");
  }
  // the end record is in the last 64 KB (it can be followed by a comment)
  const std::uint64_t tailSize = std::min<std::uint64_t>(size - baseOffset, 65557);
  std::vector<std::uint8_t> tail(static_cast<std::size_t>(tailSize));
  bool ok = seekTo(f, size - tailSize) && std::fread(tail.data(), 1, tail.size(), f) == tail.size();
  std::size_t at = std::string::npos;
  if (ok) {
    for (std::size_t i = tail.size() - 22 + 1; i-- > 0;) {
      if (get32(&tail[i]) == 0x06054b50) {
        at = i;
        break;
      }
    }
  }
  if (!ok || at == std::string::npos) {
    std::fclose(f);
    return fail("zip の一覧が見つかりません");
  }
  const std::uint32_t count = get16(&tail[at + 10]);
  const std::uint32_t dirSize = get32(&tail[at + 12]);
  const std::uint32_t dirOffset = get32(&tail[at + 16]);
  std::vector<std::uint8_t> dir(dirSize);
  ok = seekTo(f, baseOffset + dirOffset) && (dirSize == 0 || std::fread(dir.data(), 1, dir.size(), f) == dir.size());
  std::fclose(f);
  if (!ok) return fail("zip の一覧を読めません");
  std::size_t p = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    if (p + 46 > dir.size() || get32(&dir[p]) != 0x02014b50) return fail("zip の一覧が壊れています");
    ZipEntry e;
    e.method = static_cast<std::uint16_t>(get16(&dir[p + 10]));
    e.crc = get32(&dir[p + 16]);
    e.compressedSize = get32(&dir[p + 20]);
    e.size = get32(&dir[p + 24]);
    const std::size_t nameLen = get16(&dir[p + 28]), extraLen = get16(&dir[p + 30]), commentLen = get16(&dir[p + 32]);
    e.headerOffset = get32(&dir[p + 42]);
    if (p + 46 + nameLen > dir.size()) return fail("zip の一覧が壊れています");
    e.name.assign(reinterpret_cast<const char*>(&dir[p + 46]), nameLen);
    out.push_back(std::move(e));
    p += 46 + nameLen + extraLen + commentLen;
  }
  return true;
}

bool readZipEntry(const fs::path& file, const ZipEntry& entry, std::vector<std::uint8_t>& out, std::string* error,
                  std::uint64_t baseOffset) {
  out.clear();
  auto fail = [&](const char* why) {
    if (error) *error = why;
    return false;
  };
  if (entry.size > 0x7FFFFFFFull || entry.compressedSize > 0x7FFFFFFFull) return fail("大きすぎて読めません");
  std::FILE* f = openFile(file, L"rb");
  if (!f) return fail("zip を開けません");
  std::uint8_t local[30];
  bool ok = seekTo(f, baseOffset + entry.headerOffset) && std::fread(local, 1, 30, f) == 30 && get32(local) == 0x04034b50;
  std::vector<std::uint8_t> body(static_cast<std::size_t>(entry.compressedSize));
  if (ok) {
    const std::uint64_t dataAt = baseOffset + entry.headerOffset + 30 + get16(local + 26) + get16(local + 28);
    ok = seekTo(f, dataAt) && (body.empty() || std::fread(body.data(), 1, body.size(), f) == body.size());
  }
  std::fclose(f);
  if (!ok) return fail("zip の中のファイルを読めません");
  if (entry.method == 0) {
    out = std::move(body);
  } else if (entry.method == 8) {
    out.resize(static_cast<std::size_t>(entry.size));
    const int n = stbi_zlib_decode_noheader_buffer(reinterpret_cast<char*>(out.data()), static_cast<int>(out.size()),
                                                   reinterpret_cast<const char*>(body.data()), static_cast<int>(body.size()));
    if (n != static_cast<int>(entry.size)) return fail("zip の中のファイルを展開できません");
  } else {
    return fail("この圧縮方式は読めません");
  }
  if (crc32(out.data(), out.size()) != entry.crc) return fail("zip の中のファイルが壊れています（CRC が合いません）");
  return true;
}

}  // namespace devibe::packaging
