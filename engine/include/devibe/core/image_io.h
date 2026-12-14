#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace devibe {

// Reads a PNG / JPEG / TGA / BMP file (UTF-8 path) as RGBA, rows top to bottom.
bool loadImage(const std::string& path, int& width, int& height, std::vector<std::uint8_t>& rgba);

// Writes RGBA pixels (rows top to bottom) as a PNG file. Returns false on failure.
bool writePng(const std::string& path, int width, int height, const std::vector<std::uint8_t>& rgba);

// Same, but into memory (empty on failure). Used to embed pictures in exported files.
std::vector<std::uint8_t> encodePng(int width, int height, const std::vector<std::uint8_t>& rgba);

}  // namespace devibe
