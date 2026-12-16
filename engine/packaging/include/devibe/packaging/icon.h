#pragma once
// A game's icon from one PNG: the sizes Windows asks for (Explorer, task bar, title bar).

#include <cstdint>
#include <vector>

namespace devibe::packaging {

struct IconImage {
  int size = 0;                    // pixels, square
  std::vector<std::uint8_t> data;  // as stored in an .ico / an exe: a PNG file (256) or a DIB (smaller)
};

// RGBA, rows top to bottom. Smooth when shrinking (averages the covered pixels).
std::vector<std::uint8_t> resizeRgba(const std::vector<std::uint8_t>& rgba, int width, int height, int outWidth, int outHeight);
// Centered on a transparent square (does nothing to a square picture).
std::vector<std::uint8_t> padToSquare(const std::vector<std::uint8_t>& rgba, int width, int height, int& side);

// 256 (PNG), 64, 48, 32, 24, 16 (32-bit DIB). Empty if the picture is not usable.
std::vector<IconImage> buildIconImages(const std::vector<std::uint8_t>& rgba, int width, int height);
// The same pictures as one .ico file.
std::vector<std::uint8_t> buildIco(const std::vector<IconImage>& images);

}  // namespace devibe::packaging
