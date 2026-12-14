// png2ico: wraps a PNG picture into a Windows .ico file (Windows Vista and later read PNG icons).
// Used by the build to give DevibeSandbox.exe the picture in branding/icon.png.
//   png2ico <in.png> <out.ico>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: png2ico in.png out.ico\n");
    return 2;
  }
  std::ifstream in(argv[1], std::ios::binary);
  const std::vector<unsigned char> png((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  static const unsigned char kSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  if (png.size() < 24 || !std::equal(kSignature, kSignature + 8, png.begin())) {
    std::fprintf(stderr, "png2ico: %s is not a PNG file\n", argv[1]);
    return 1;
  }
  auto be32 = [&](std::size_t at) {
    return (std::uint32_t{png[at]} << 24) | (std::uint32_t{png[at + 1]} << 16) | (std::uint32_t{png[at + 2]} << 8) |
           std::uint32_t{png[at + 3]};
  };
  const std::uint32_t w = be32(16), h = be32(20);
  if (w > 256 || h > 256) {
    std::fprintf(stderr, "png2ico: %s is %ux%u; icons can be at most 256x256\n", argv[1], w, h);
    return 1;
  }
  std::vector<unsigned char> ico;
  auto u16 = [&](std::uint32_t v) { ico.push_back(v & 0xFF); ico.push_back((v >> 8) & 0xFF); };
  auto u32 = [&](std::uint32_t v) { u16(v & 0xFFFF); u16(v >> 16); };
  u16(0);  // reserved
  u16(1);  // type: icon
  u16(1);  // one picture
  ico.push_back(static_cast<unsigned char>(w == 256 ? 0 : w));
  ico.push_back(static_cast<unsigned char>(h == 256 ? 0 : h));
  ico.push_back(0);  // no palette
  ico.push_back(0);
  u16(1);   // planes
  u16(32);  // bits per pixel
  u32(static_cast<std::uint32_t>(png.size()));
  u32(6 + 16);  // the picture starts right after this header
  ico.insert(ico.end(), png.begin(), png.end());
  std::ofstream out(argv[2], std::ios::binary);
  out.write(reinterpret_cast<const char*>(ico.data()), static_cast<std::streamsize>(ico.size()));
  return out ? 0 : 1;
}
