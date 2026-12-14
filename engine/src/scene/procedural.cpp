#include "devibe/scene/procedural.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace devibe::scene {
namespace {

struct Color {
  std::uint8_t r, g, b, a = 255;
};

class Canvas {
 public:
  Canvas(int w, int h) : img_{w, h, std::vector<std::uint8_t>(static_cast<std::size_t>(w) * h * 4, 0)} {}

  void set(int x, int y, Color c) {
    if (x < 0 || y < 0 || x >= img_.width || y >= img_.height) return;
    std::uint8_t* p = &img_.rgba[(static_cast<std::size_t>(y) * img_.width + x) * 4];
    p[0] = c.r;
    p[1] = c.g;
    p[2] = c.b;
    p[3] = c.a;
  }

  // Paints every pixel whose center satisfies inside(x, y).
  template <class Inside>
  void fill(Color c, Inside inside) {
    for (int y = 0; y < img_.height; ++y)
      for (int x = 0; x < img_.width; ++x)
        if (inside(x + 0.5f, y + 0.5f)) set(x, y, c);
  }

  void rect(float x0, float y0, float x1, float y1, Color c) {
    fill(c, [=](float x, float y) { return x >= x0 && x < x1 && y >= y0 && y < y1; });
  }
  void circle(float cx, float cy, float r, Color c) {
    fill(c, [=](float x, float y) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r; });
  }
  void triangle(float apexX, float apexY, float baseY, float halfWidth, Color c) {
    fill(c, [=](float x, float y) {
      if (y < apexY || y > baseY) return false;
      return std::abs(x - apexX) <= halfWidth * (y - apexY) / (baseY - apexY);
    });
  }

  // Adds an edge of `c` around everything drawn so far (the cut-out paper border).
  void outline(int radius, Color c) {
    const Image before = img_;
    for (int y = 0; y < img_.height; ++y) {
      for (int x = 0; x < img_.width; ++x) {
        if (before.alphaAt(x, y) != 0) continue;
        bool near = false;
        for (int dy = -radius; dy <= radius && !near; ++dy)
          for (int dx = -radius; dx <= radius && !near; ++dx) {
            const int nx = x + dx, ny = y + dy;
            if (dx * dx + dy * dy > radius * radius) continue;
            if (nx < 0 || ny < 0 || nx >= img_.width || ny >= img_.height) continue;
            near = before.alphaAt(nx, ny) != 0;
          }
        if (near) set(x, y, c);
      }
    }
  }

  Image take() { return std::move(img_); }

 private:
  Image img_;
};

constexpr Color kPaper{250, 248, 240};
constexpr Color kPaperEdge{196, 190, 178};

}  // namespace

Image makeCheckerImage() {
  Canvas c(2, 2);
  c.set(0, 0, {122, 178, 92});
  c.set(1, 1, {122, 178, 92});
  c.set(1, 0, {110, 164, 84});
  c.set(0, 1, {110, 164, 84});
  return c.take();
}

Image makePaperCharacterImage() {
  Canvas c(64, 96);
  const Color skin{242, 201, 156};
  // legs + shoes
  c.rect(22, 66, 29, 88, {52, 62, 96});
  c.rect(35, 66, 42, 88, {52, 62, 96});
  c.rect(20, 86, 31, 92, {48, 36, 32});
  c.rect(34, 86, 45, 92, {48, 36, 32});
  // arms
  c.rect(12, 42, 19, 64, skin);
  c.rect(45, 42, 52, 64, skin);
  // body (rounded)
  c.fill({224, 90, 60}, [](float x, float y) {
    const float x0 = 17, x1 = 47, y0 = 38, y1 = 72, r = 6;
    const float cx = std::clamp(x, x0 + r, x1 - r);
    const float cy = std::clamp(y, y0 + r, y1 - r);
    return x >= x0 && x < x1 && y >= y0 && y < y1 && (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
  });
  // head, hair (on the back of the head: the character faces right), eye, cheek
  c.circle(32, 24, 14, skin);
  c.fill({92, 60, 40}, [](float x, float y) {
    const bool inHead = (x - 32) * (x - 32) + (y - 24) * (y - 24) <= 14.5f * 14.5f;
    return inHead && (y < 19 || (x < 27 && y < 31));
  });
  c.circle(39, 25, 2.2f, {40, 30, 30});
  c.circle(42, 31, 2.4f, {240, 150, 140});
  c.outline(3, kPaper);
  c.outline(1, kPaperEdge);
  return c.take();
}

Image makePaperTreeImage() {
  Canvas c(64, 96);
  c.rect(28, 66, 36, 93, {120, 84, 56});
  c.triangle(32, 38, 76, 28, {64, 128, 66});
  c.triangle(32, 22, 60, 24, {76, 142, 74});
  c.triangle(32, 6, 42, 18, {90, 158, 84});
  c.outline(3, kPaper);
  c.outline(1, kPaperEdge);
  return c.take();
}

Image makeShadowImage() {
  Canvas c(64, 64);
  for (int y = 0; y < 64; ++y) {
    for (int x = 0; x < 64; ++x) {
      const float dx = (x + 0.5f - 32.0f) / 32.0f;
      const float dy = (y + 0.5f - 32.0f) / 32.0f;
      const float d2 = dx * dx + dy * dy;
      if (d2 >= 1.0f) continue;
      const float a = 160.0f * (1.0f - d2) * (1.0f - d2);
      c.set(x, y, {20, 34, 22, static_cast<std::uint8_t>(a)});
    }
  }
  return c.take();
}

MeshData makeBillboardQuad() {
  // Texture rows run top to bottom, so v = 0 is the top of the picture.
  return {{{{-0.5f, 0.0f, 0.0f}, {0.0f, 1.0f}},
           {{0.5f, 0.0f, 0.0f}, {1.0f, 1.0f}},
           {{0.5f, 1.0f, 0.0f}, {1.0f, 0.0f}},
           {{-0.5f, 1.0f, 0.0f}, {0.0f, 0.0f}}},
          {0, 1, 2, 0, 2, 3}};
}

MeshData makeGroundQuad() {
  return {{{{-0.5f, 0.0f, -0.5f}, {0.0f, 0.0f}},
           {{0.5f, 0.0f, -0.5f}, {1.0f, 0.0f}},
           {{0.5f, 0.0f, 0.5f}, {1.0f, 1.0f}},
           {{-0.5f, 0.0f, 0.5f}, {0.0f, 1.0f}}},
          {0, 2, 1, 0, 3, 2}};
}

}  // namespace devibe::scene
