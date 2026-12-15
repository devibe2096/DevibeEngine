#include "devibe/packaging/icon.h"

#include <algorithm>
#include <cmath>

#include "devibe/core/image_io.h"

namespace devibe::packaging {

namespace {
void put16(std::vector<std::uint8_t>& v, std::uint32_t x) {
  v.push_back(static_cast<std::uint8_t>(x & 0xFF));
  v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
}
void put32(std::vector<std::uint8_t>& v, std::uint32_t x) {
  put16(v, x & 0xFFFF);
  put16(v, x >> 16);
}

// What an icon smaller than 256 is inside an .ico: a bitmap header (height counted twice), the
// pixels bottom row first as B G R A, then a 1-bit mask (0 = use the alpha above).
std::vector<std::uint8_t> dibOf(const std::vector<std::uint8_t>& rgba, int size) {
  std::vector<std::uint8_t> out;
  put32(out, 40);
  put32(out, static_cast<std::uint32_t>(size));
  put32(out, static_cast<std::uint32_t>(size * 2));
  put16(out, 1);
  put16(out, 32);
  put32(out, 0);  // not compressed
  put32(out, 0);
  put32(out, 0);
  put32(out, 0);
  put32(out, 0);
  put32(out, 0);
  for (int y = size - 1; y >= 0; --y) {
    for (int x = 0; x < size; ++x) {
      const std::uint8_t* p = &rgba[(static_cast<std::size_t>(y) * size + x) * 4];
      out.push_back(p[2]);
      out.push_back(p[1]);
      out.push_back(p[0]);
      out.push_back(p[3]);
    }
  }
  const int maskRow = ((size + 31) / 32) * 4;
  for (int y = size - 1; y >= 0; --y) {
    std::vector<std::uint8_t> row(static_cast<std::size_t>(maskRow), 0);
    for (int x = 0; x < size; ++x)
      if (rgba[(static_cast<std::size_t>(y) * size + x) * 4 + 3] == 0) row[static_cast<std::size_t>(x / 8)] |= static_cast<std::uint8_t>(0x80 >> (x % 8));
    out.insert(out.end(), row.begin(), row.end());
  }
  return out;
}
}  // namespace

std::vector<std::uint8_t> resizeRgba(const std::vector<std::uint8_t>& rgba, int w, int h, int ow, int oh) {
  std::vector<std::uint8_t> out;
  if (w <= 0 || h <= 0 || ow <= 0 || oh <= 0 || rgba.size() < static_cast<std::size_t>(w) * h * 4) return out;
  out.resize(static_cast<std::size_t>(ow) * oh * 4);
  const double sx = static_cast<double>(w) / ow, sy = static_cast<double>(h) / oh;
  for (int oy = 0; oy < oh; ++oy) {
    // the source rows this output row covers (at least a little of one row)
    const double y0 = oy * sy, y1 = std::max(y0 + 1e-6, (oy + 1) * sy);
    for (int ox = 0; ox < ow; ++ox) {
      const double x0 = ox * sx, x1 = std::max(x0 + 1e-6, (ox + 1) * sx);
      double r = 0, g = 0, b = 0, a = 0, area = 0;
      for (int y = static_cast<int>(std::floor(y0)); y < h && y < static_cast<int>(std::ceil(y1)); ++y) {
        const double wy = std::min<double>(y + 1, y1) - std::max<double>(y, y0);
        if (wy <= 0) continue;
        for (int x = static_cast<int>(std::floor(x0)); x < w && x < static_cast<int>(std::ceil(x1)); ++x) {
          const double wx = std::min<double>(x + 1, x1) - std::max<double>(x, x0);
          if (wx <= 0) continue;
          const std::uint8_t* p = &rgba[(static_cast<std::size_t>(y) * w + x) * 4];
          const double weight = wx * wy, alpha = p[3] / 255.0;
          // colors count by how solid they are, so see-through pixels do not darken the edges
          r += p[0] * alpha * weight;
          g += p[1] * alpha * weight;
          b += p[2] * alpha * weight;
          a += alpha * weight;
          area += weight;
        }
      }
      std::uint8_t* q = &out[(static_cast<std::size_t>(oy) * ow + ox) * 4];
      if (a > 1e-9 && area > 0) {
        q[0] = static_cast<std::uint8_t>(std::clamp(std::lround(r / a), 0L, 255L));
        q[1] = static_cast<std::uint8_t>(std::clamp(std::lround(g / a), 0L, 255L));
        q[2] = static_cast<std::uint8_t>(std::clamp(std::lround(b / a), 0L, 255L));
        q[3] = static_cast<std::uint8_t>(std::clamp(std::lround(a / area * 255.0), 0L, 255L));
      } else {
        q[0] = q[1] = q[2] = q[3] = 0;
      }
    }
  }
  return out;
}

std::vector<std::uint8_t> padToSquare(const std::vector<std::uint8_t>& rgba, int w, int h, int& side) {
  side = std::max(w, h);
  if (w == h || w <= 0 || h <= 0 || rgba.size() < static_cast<std::size_t>(w) * h * 4) return rgba;
  std::vector<std::uint8_t> out(static_cast<std::size_t>(side) * side * 4, 0);
  const int offX = (side - w) / 2, offY = (side - h) / 2;
  for (int y = 0; y < h; ++y)
    std::copy_n(&rgba[static_cast<std::size_t>(y) * w * 4], static_cast<std::size_t>(w) * 4,
                &out[(static_cast<std::size_t>(y + offY) * side + offX) * 4]);
  return out;
}

std::vector<IconImage> buildIconImages(const std::vector<std::uint8_t>& rgbaIn, int w, int h) {
  std::vector<IconImage> out;
  if (w <= 0 || h <= 0 || rgbaIn.size() < static_cast<std::size_t>(w) * h * 4) return out;
  int side = 0;
  const std::vector<std::uint8_t> square = padToSquare(rgbaIn, w, h, side);
  for (int size : {256, 64, 48, 32, 24, 16}) {
    const std::vector<std::uint8_t> px = size == side ? square : resizeRgba(square, side, side, size, size);
    if (px.empty()) return {};
    IconImage img;
    img.size = size;
    img.data = size == 256 ? encodePng(size, size, px) : dibOf(px, size);
    if (img.data.empty()) return {};
    out.push_back(std::move(img));
  }
  return out;
}

std::vector<std::uint8_t> buildIco(const std::vector<IconImage>& images) {
  std::vector<std::uint8_t> out;
  if (images.empty()) return out;
  put16(out, 0);
  put16(out, 1);
  put16(out, static_cast<std::uint32_t>(images.size()));
  std::uint32_t offset = 6 + 16 * static_cast<std::uint32_t>(images.size());
  for (const IconImage& i : images) {
    out.push_back(static_cast<std::uint8_t>(i.size >= 256 ? 0 : i.size));
    out.push_back(static_cast<std::uint8_t>(i.size >= 256 ? 0 : i.size));
    out.push_back(0);
    out.push_back(0);
    put16(out, 1);
    put16(out, 32);
    put32(out, static_cast<std::uint32_t>(i.data.size()));
    put32(out, offset);
    offset += static_cast<std::uint32_t>(i.data.size());
  }
  for (const IconImage& i : images) out.insert(out.end(), i.data.begin(), i.data.end());
  return out;
}

}  // namespace devibe::packaging
