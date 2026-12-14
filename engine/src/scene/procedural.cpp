#include "devibe/scene/procedural.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include <glm/glm.hpp>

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

Image makeRingImage() {
  Canvas c(64, 64);
  for (int y = 0; y < 64; ++y) {
    for (int x = 0; x < 64; ++x) {
      const float dx = (x + 0.5f - 32.0f) / 32.0f;
      const float dy = (y + 0.5f - 32.0f) / 32.0f;
      const float d = std::sqrt(dx * dx + dy * dy);
      const float a = 1.0f - std::abs(d - 0.86f) / 0.10f;
      if (a <= 0.0f) continue;
      c.set(x, y, {255, 255, 255, static_cast<std::uint8_t>(std::min(a * 1.6f, 1.0f) * 230.0f)});
    }
  }
  return c.take();
}

Image makePrototypeGridImage() {
  Canvas c(64, 64);
  c.rect(0, 0, 64, 64, {244, 244, 244});
  c.rect(31, 0, 33, 64, {228, 228, 228});  // faint half-meter line
  c.rect(0, 31, 64, 33, {228, 228, 228});
  c.rect(0, 0, 64, 2, {196, 196, 196});    // meter border
  c.rect(0, 62, 64, 64, {196, 196, 196});
  c.rect(0, 0, 2, 64, {196, 196, 196});
  c.rect(62, 0, 64, 64, {196, 196, 196});
  return c.take();
}

namespace {

void addQuad(MeshData& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n) {
  const auto base = static_cast<std::uint32_t>(m.vertices.size());
  m.vertices.push_back({a, {0, 1}, n});
  m.vertices.push_back({b, {1, 1}, n});
  m.vertices.push_back({c, {1, 0}, n});
  m.vertices.push_back({d, {0, 0}, n});
  for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(base + i);
}

void addTriangle(MeshData& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 n) {
  const auto base = static_cast<std::uint32_t>(m.vertices.size());
  m.vertices.push_back({a, {0, 1}, n});
  m.vertices.push_back({b, {1, 1}, n});
  m.vertices.push_back({c, {0.5f, 0}, n});
  for (std::uint32_t i : {0u, 1u, 2u}) m.indices.push_back(base + i);
}

void addDisk(MeshData& m, float y, int segments, glm::vec3 n) {
  constexpr float kTau = 6.2831853f;
  const glm::vec3 center{0.0f, y, 0.0f};
  for (int i = 0; i < segments; ++i) {
    const float a0 = kTau * i / segments, a1 = kTau * (i + 1) / segments;
    addTriangle(m, center, {0.5f * std::cos(a0), y, 0.5f * std::sin(a0)},
                {0.5f * std::cos(a1), y, 0.5f * std::sin(a1)}, n);
  }
}

}  // namespace

MeshData makeCubeMesh() {
  MeshData m;
  const float h = 0.5f;
  addQuad(m, {-h, 0, h}, {h, 0, h}, {h, 1, h}, {-h, 1, h}, {0, 0, 1});      // front
  addQuad(m, {h, 0, -h}, {-h, 0, -h}, {-h, 1, -h}, {h, 1, -h}, {0, 0, -1});  // back
  addQuad(m, {h, 0, h}, {h, 0, -h}, {h, 1, -h}, {h, 1, h}, {1, 0, 0});      // right
  addQuad(m, {-h, 0, -h}, {-h, 0, h}, {-h, 1, h}, {-h, 1, -h}, {-1, 0, 0});  // left
  addQuad(m, {-h, 1, h}, {h, 1, h}, {h, 1, -h}, {-h, 1, -h}, {0, 1, 0});    // top
  addQuad(m, {-h, 0, -h}, {h, 0, -h}, {h, 0, h}, {-h, 0, h}, {0, -1, 0});    // bottom
  return m;
}

MeshData makeRampMesh() {
  MeshData m;
  const float h = 0.5f;
  addQuad(m, {-h, 0, -h}, {h, 0, -h}, {h, 0, h}, {-h, 0, h}, {0, -1, 0});    // bottom
  addQuad(m, {h, 0, -h}, {-h, 0, -h}, {-h, 1, -h}, {h, 1, -h}, {0, 0, -1});  // tall back
  addQuad(m, {-h, 0, h}, {h, 0, h}, {h, 1, -h}, {-h, 1, -h},
          glm::normalize(glm::vec3{0, 1, 1}));                               // slope
  addTriangle(m, {h, 0, h}, {h, 0, -h}, {h, 1, -h}, {1, 0, 0});
  addTriangle(m, {-h, 0, -h}, {-h, 0, h}, {-h, 1, -h}, {-1, 0, 0});
  return m;
}

MeshData makeCylinderMesh(int segments) {
  MeshData m;
  constexpr float kTau = 6.2831853f;
  for (int i = 0; i < segments; ++i) {
    const float a0 = kTau * i / segments, a1 = kTau * (i + 1) / segments;
    const glm::vec3 n0{std::cos(a0), 0, std::sin(a0)}, n1{std::cos(a1), 0, std::sin(a1)};
    const auto base = static_cast<std::uint32_t>(m.vertices.size());
    m.vertices.push_back({{0.5f * n0.x, 0, 0.5f * n0.z}, {0, 1}, n0});
    m.vertices.push_back({{0.5f * n1.x, 0, 0.5f * n1.z}, {1, 1}, n1});
    m.vertices.push_back({{0.5f * n1.x, 1, 0.5f * n1.z}, {1, 0}, n1});
    m.vertices.push_back({{0.5f * n0.x, 1, 0.5f * n0.z}, {0, 0}, n0});
    for (std::uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(base + k);
  }
  addDisk(m, 1.0f, segments, {0, 1, 0});
  addDisk(m, 0.0f, segments, {0, -1, 0});
  return m;
}

MeshData makeConeMesh(int segments) {
  MeshData m;
  constexpr float kTau = 6.2831853f;
  for (int i = 0; i < segments; ++i) {
    const float a0 = kTau * i / segments, a1 = kTau * (i + 1) / segments;
    const float am = 0.5f * (a0 + a1);
    // side normal of a cone with radius 0.5 and height 1
    const glm::vec3 n = glm::normalize(glm::vec3{std::cos(am), 0.5f, std::sin(am)});
    addTriangle(m, {0.5f * std::cos(a0), 0, 0.5f * std::sin(a0)},
                {0.5f * std::cos(a1), 0, 0.5f * std::sin(a1)}, {0, 1, 0}, n);
  }
  addDisk(m, 0.0f, segments, {0, -1, 0});
  return m;
}

MeshData makeSphereMesh(int stacks, int slices) {
  MeshData m;
  constexpr float kPi = 3.14159265f;
  for (int i = 0; i <= stacks; ++i) {
    const float v = static_cast<float>(i) / stacks;
    const float phi = v * kPi;
    for (int j = 0; j <= slices; ++j) {
      const float u = static_cast<float>(j) / slices;
      const float theta = u * 2.0f * kPi;
      const glm::vec3 n{std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta)};
      m.vertices.push_back({glm::vec3{0, 0.5f, 0} + n * 0.5f, {u, v}, n});
    }
  }
  const auto row = static_cast<std::uint32_t>(slices + 1);
  for (int i = 0; i < stacks; ++i) {
    for (int j = 0; j < slices; ++j) {
      const std::uint32_t a = static_cast<std::uint32_t>(i) * row + static_cast<std::uint32_t>(j);
      const std::uint32_t b = a + row;
      for (std::uint32_t k : {a, b, a + 1, a + 1, b, b + 1}) m.indices.push_back(k);
    }
  }
  return m;
}

MeshData makeBillboardQuad() {
  // Texture rows run top to bottom, so v = 0 is the top of the picture.
  return {{{{-0.5f, 0.0f, 0.0f}, {0.0f, 1.0f}, {0, 0, 1}},
           {{0.5f, 0.0f, 0.0f}, {1.0f, 1.0f}, {0, 0, 1}},
           {{0.5f, 1.0f, 0.0f}, {1.0f, 0.0f}, {0, 0, 1}},
           {{-0.5f, 1.0f, 0.0f}, {0.0f, 0.0f}, {0, 0, 1}}},
          {0, 1, 2, 0, 2, 3}};
}

MeshData makeGroundQuad() {
  return {{{{-0.5f, 0.0f, -0.5f}, {0.0f, 0.0f}, {0, 1, 0}},
           {{0.5f, 0.0f, -0.5f}, {1.0f, 0.0f}, {0, 1, 0}},
           {{0.5f, 0.0f, 0.5f}, {1.0f, 1.0f}, {0, 1, 0}},
           {{-0.5f, 0.0f, 0.5f}, {0.0f, 1.0f}, {0, 1, 0}}},
          {0, 2, 1, 0, 3, 2}};
}

}  // namespace devibe::scene
