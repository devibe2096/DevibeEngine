#pragma once
// Writing and reading .zip files (deflate or stored, UTF-8 names so Japanese file names survive).
// Up to 4 GB and 65535 files (no Zip64 yet).

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace devibe::packaging {

std::uint32_t crc32(const std::uint8_t* data, std::size_t size, std::uint32_t previous = 0);

class ZipWriter {
 public:
  explicit ZipWriter(const std::filesystem::path& file);
  ~ZipWriter();
  ZipWriter(const ZipWriter&) = delete;
  ZipWriter& operator=(const ZipWriter&) = delete;

  bool ok() const { return file_ != nullptr && error_.empty(); }
  const std::string& error() const { return error_; }

  // name: path inside the zip with '/' ("MyGame/data/scenes/main.scene.json").
  bool addFile(const std::string& name, const std::filesystem::path& source);
  bool addData(const std::string& name, const std::vector<std::uint8_t>& data);
  // Writes the list of files at the end and closes. Nothing can be added after it.
  bool finish();

  std::uint64_t bytesWritten() const { return offset_; }
  std::size_t fileCount() const { return entries_.size(); }

 private:
  struct Entry {
    std::string name;
    std::uint32_t crc = 0, compressed = 0, size = 0, offset = 0;
    std::uint16_t method = 0, dosTime = 0, dosDate = 0;
  };
  bool write(const void* data, std::size_t size);
  bool begin(Entry& e);  // the local header
  bool fail(const std::string& why);

  std::FILE* file_ = nullptr;
  std::uint64_t offset_ = 0;
  std::vector<Entry> entries_;
  std::string error_;
  bool finished_ = false;
};

struct ZipEntry {
  std::string name;
  std::uint64_t size = 0, compressedSize = 0, headerOffset = 0;
  std::uint32_t crc = 0;
  std::uint16_t method = 0;  // 0 stored, 8 deflate
};
// The files in a zip. baseOffset: where the zip starts inside the file (a zip stuck to the end of
// an .exe, like the installer's).
bool readZipDirectory(const std::filesystem::path& file, std::vector<ZipEntry>& out, std::string* error = nullptr,
                      std::uint64_t baseOffset = 0);
// One file's bytes, checked against its CRC.
bool readZipEntry(const std::filesystem::path& file, const ZipEntry& entry, std::vector<std::uint8_t>& out,
                  std::string* error = nullptr, std::uint64_t baseOffset = 0);

}  // namespace devibe::packaging
