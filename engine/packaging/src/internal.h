#pragma once

// Small helpers shared by the packaging sources (not part of the public headers).
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace devibe::packaging {

// ASCII lower case.
inline std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

// Little-endian 16 and 32 bit numbers, added to the end.
inline void put16(std::vector<std::uint8_t>& v, std::uint32_t x) {
  v.push_back(static_cast<std::uint8_t>(x & 0xFF));
  v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
}
inline void put32(std::vector<std::uint8_t>& v, std::uint32_t x) {
  put16(v, x & 0xFFFF);
  put16(v, x >> 16);
}

}  // namespace devibe::packaging
