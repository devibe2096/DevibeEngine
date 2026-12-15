// Shape against shape: how far apart (GJK on the shapes' cores, plus their rounding), the way out
// when they overlap (the cheapest of a set of directions, like the separating axis test), rays,
// and moving shapes (conservative advancement: step by the gap until it closes).

#include <algorithm>
#include <cmath>
#include <limits>

#include "devibe/collision/collision.h"

namespace devibe::collision {
namespace {

constexpr float kTiny = 1e-6f;
constexpr float kSkin = 1e-3f;  // "touching" distance of moving shapes

// A sphere is a point with a radius around it, a capsule a line with a radius: that radius is the margin.
float marginOf(const Shape& s) {
  return s.type == Shape::Type::Sphere || s.type == Shape::Type::Capsule ? s.radius : 0.0f;
}

// The farthest point of the shape's core (the shape without its margin) in a direction.
glm::vec3 coreSupport(const Shape& s, const Pose& p, const glm::vec3& d) {
  const glm::vec3 l = glm::transpose(p.basis) * d;  // the direction as the shape sees it
  glm::vec3 r{0.0f};
  auto ellipse = [](float rx, float rz, float dx, float dz, float& ox, float& oz) {
    const float kx = rx * dx, kz = rz * dz;
    const float len = std::sqrt(kx * kx + kz * kz);
    if (len > kTiny) {
      ox = rx * kx / len;
      oz = rz * kz / len;
    }
  };
  switch (s.type) {
    case Shape::Type::Sphere:
      break;  // a point
    case Shape::Type::Capsule: {
      const float h = std::max(0.0f, s.halfHeight - s.radius);
      r.y = l.y >= 0.0f ? h : -h;
      break;
    }
    case Shape::Type::Box:
      r = {l.x >= 0.0f ? s.half.x : -s.half.x, l.y >= 0.0f ? s.half.y : -s.half.y, l.z >= 0.0f ? s.half.z : -s.half.z};
      break;
    case Shape::Type::Ellipsoid: {
      const glm::vec3 k = s.half * l;
      const float len = glm::length(k);
      if (len > kTiny) r = s.half * k / len;
      break;
    }
    case Shape::Type::Cylinder:
      r.y = l.y >= 0.0f ? s.halfHeight : -s.halfHeight;
      ellipse(s.half.x, s.half.z, l.x, l.z, r.x, r.z);
      break;
    case Shape::Type::Cone: {
      const glm::vec3 tip{0.0f, s.halfHeight, 0.0f};
      glm::vec3 rim{0.0f, -s.halfHeight, 0.0f};
      ellipse(s.half.x, s.half.z, l.x, l.z, rim.x, rim.z);
      r = glm::dot(tip, l) >= glm::dot(rim, l) ? tip : rim;
      break;
    }
    case Shape::Type::Convex: {
      float best = -std::numeric_limits<float>::max();
      for (const glm::vec3& pt : s.points) {
        const float v = glm::dot(pt, l);
        if (v > best) {
          best = v;
          r = pt;
        }
      }
      break;
    }
  }
  return p.position + p.basis * r;
}

// ---- GJK: the distance between two convex cores

struct Vertex {
  glm::vec3 w{0.0f}, a{0.0f}, b{0.0f};  // a point of A, one of B, and their difference
};

struct Simplex {
  Vertex v[4];
  float bary[4] = {1.0f, 0.0f, 0.0f, 0.0f};
  int n = 0;
};

struct Bary3 {
  glm::vec3 point{0.0f};
  float u = 0.0f, v = 0.0f, w = 0.0f;
};

// The point of triangle abc nearest to the origin (Ericson, Real-Time Collision Detection 5.1.5).
Bary3 closestOnTriangle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
  const glm::vec3 ab = b - a, ac = c - a, ap = -a;
  const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
  if (d1 <= 0.0f && d2 <= 0.0f) return {a, 1.0f, 0.0f, 0.0f};
  const glm::vec3 bp = -b;
  const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
  if (d3 >= 0.0f && d4 <= d3) return {b, 0.0f, 1.0f, 0.0f};
  const float vc = d1 * d4 - d3 * d2;
  if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
    const float v = d1 - d3 != 0.0f ? d1 / (d1 - d3) : 0.0f;
    return {a + ab * v, 1.0f - v, v, 0.0f};
  }
  const glm::vec3 cp = -c;
  const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
  if (d6 >= 0.0f && d5 <= d6) return {c, 0.0f, 0.0f, 1.0f};
  const float vb = d5 * d2 - d1 * d6;
  if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
    const float w = d2 - d6 != 0.0f ? d2 / (d2 - d6) : 0.0f;
    return {a + ac * w, 1.0f - w, 0.0f, w};
  }
  const float va = d3 * d6 - d5 * d4;
  if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
    const float sum = (d4 - d3) + (d5 - d6);
    const float w = sum != 0.0f ? (d4 - d3) / sum : 0.0f;
    return {b + (c - b) * w, 0.0f, 1.0f - w, w};
  }
  const float sum = va + vb + vc;
  if (std::abs(sum) < 1e-30f) return {a, 1.0f, 0.0f, 0.0f};  // a triangle with no area
  const float v = vb / sum, w = vc / sum;
  return {a + ab * v + ac * w, 1.0f - v - w, v, w};
}

// Keeps only the part of the simplex that holds the point nearest to the origin, and gives that
// point. False when the origin is inside the tetrahedron (the cores overlap).
bool reduce(Simplex& s, glm::vec3& closest) {
  auto keep = [&](const Vertex* verts, const float* weights, int count) {
    Simplex out;
    for (int i = 0; i < count; ++i) {
      if (weights[i] <= 0.0f) continue;
      out.v[out.n] = verts[i];
      out.bary[out.n] = weights[i];
      ++out.n;
    }
    if (out.n == 0) {  // cannot happen with weights that add up to 1; stay safe
      out.v[0] = verts[0];
      out.bary[0] = 1.0f;
      out.n = 1;
    }
    s = out;
  };
  switch (s.n) {
    case 1:
      s.bary[0] = 1.0f;
      closest = s.v[0].w;
      return true;
    case 2: {
      const glm::vec3 a = s.v[0].w, ab = s.v[1].w - a;
      const float len2 = glm::dot(ab, ab);
      const float t = len2 > 0.0f ? std::clamp(-glm::dot(a, ab) / len2, 0.0f, 1.0f) : 0.0f;
      closest = a + ab * t;
      const Vertex verts[2] = {s.v[0], s.v[1]};
      const float weights[2] = {1.0f - t, t};
      keep(verts, weights, 2);
      return true;
    }
    case 3: {
      const Bary3 r = closestOnTriangle(s.v[0].w, s.v[1].w, s.v[2].w);
      closest = r.point;
      const Vertex verts[3] = {s.v[0], s.v[1], s.v[2]};
      const float weights[3] = {r.u, r.v, r.w};
      keep(verts, weights, 3);
      return true;
    }
    default: {
      // each face (three corners), and the corner opposite to it
      static const int faces[4][4] = {{0, 1, 2, 3}, {0, 2, 3, 1}, {0, 3, 1, 2}, {1, 3, 2, 0}};
      float best = std::numeric_limits<float>::max();
      int bestFace = -1;
      Bary3 bestR;
      for (int f = 0; f < 4; ++f) {
        const glm::vec3& a = s.v[faces[f][0]].w;
        const glm::vec3& b = s.v[faces[f][1]].w;
        const glm::vec3& c = s.v[faces[f][2]].w;
        const glm::vec3& d = s.v[faces[f][3]].w;
        const glm::vec3 n = glm::cross(b - a, c - a);
        const float toOrigin = glm::dot(-a, n), toOpposite = glm::dot(d - a, n);
        const bool flat = std::abs(toOpposite) <= 1e-7f * glm::length(n) * glm::length(d - a);
        if (!flat && toOrigin * toOpposite >= 0.0f) continue;  // the origin is on the inner side of this face
        const Bary3 r = closestOnTriangle(a, b, c);
        const float d2 = glm::dot(r.point, r.point);
        if (d2 < best) {
          best = d2;
          bestFace = f;
          bestR = r;
        }
      }
      if (bestFace < 0) return false;  // inside
      closest = bestR.point;
      const Vertex verts[3] = {s.v[faces[bestFace][0]], s.v[faces[bestFace][1]], s.v[faces[bestFace][2]]};
      const float weights[3] = {bestR.u, bestR.v, bestR.w};
      keep(verts, weights, 3);
      return true;
    }
  }
}

struct GjkOut {
  bool overlap = false;
  float distance = 0.0f;
  glm::vec3 pointA{0.0f}, pointB{0.0f};
};

GjkOut gjk(const Shape& a, const Pose& pa, const Shape& b, const Pose& pb) {
  auto sup = [&](const glm::vec3& d) {
    Vertex v;
    v.a = coreSupport(a, pa, d);
    v.b = coreSupport(b, pb, -d);
    v.w = v.a - v.b;
    return v;
  };
  GjkOut out;
  Simplex s;
  glm::vec3 v = pa.position - pb.position;
  if (glm::dot(v, v) < 1e-12f) v = glm::vec3{1.0f, 0.0f, 0.0f};
  s.v[0] = sup(-v);
  s.n = 1;
  v = s.v[0].w;
  float scale2 = std::max(1e-6f, glm::dot(v, v));
  for (int iter = 0; iter < 64; ++iter) {
    const float vv = glm::dot(v, v);
    if (vv <= 1e-12f * std::max(1.0f, scale2)) {
      out.overlap = true;
      break;
    }
    const Vertex p = sup(-v);
    scale2 = std::max(scale2, glm::dot(p.w, p.w));
    if (vv - glm::dot(v, p.w) <= 1e-6f * vv) break;  // nothing closer that way: v is the nearest point
    bool known = false;
    for (int i = 0; i < s.n; ++i) {
      const glm::vec3 diff = s.v[i].w - p.w;
      if (glm::dot(diff, diff) <= 1e-12f * std::max(1.0f, scale2)) known = true;
    }
    if (known) break;
    s.v[s.n++] = p;
    if (!reduce(s, v)) {
      out.overlap = true;
      break;
    }
  }
  for (int i = 0; i < s.n; ++i) {
    out.pointA += s.v[i].a * s.bary[i];
    out.pointB += s.v[i].b * s.bary[i];
  }
  if (!out.overlap) out.distance = glm::length(v);
  return out;
}

// The cores overlap: the cheapest way out among a set of directions (the axes of both shapes, the
// line between their middles, the crossings of their axes). Exact for boxes, close for the rest,
// and moving A by the result always gets the two apart.
Separation deepSeparation(const Shape& a, const Pose& pa, const Shape& b, const Pose& pb, bool planar) {
  glm::vec3 dirs[20];
  int count = 0;
  auto add = [&](glm::vec3 d) {
    if (planar) d.z = 0.0f;
    const float len = glm::length(d);
    if (len < 1e-4f || count >= 20) return;
    dirs[count++] = d / len;
  };
  for (int i = 0; i < 3; ++i) add(pa.basis[i]);
  for (int i = 0; i < 3; ++i) add(pb.basis[i]);
  add(pa.position - pb.position);
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) add(glm::cross(pa.basis[i], pb.basis[j]));
  if (count == 0) add(planar ? glm::vec3{0.0f, 1.0f, 0.0f} : glm::vec3{0.0f, 1.0f, 0.0f});

  float best = std::numeric_limits<float>::max();
  glm::vec3 bestDir{0.0f, 1.0f, 0.0f};
  for (int i = 0; i < count; ++i) {
    for (float sign : {1.0f, -1.0f}) {
      const glm::vec3 n = dirs[i] * sign;
      // how far A must move along n until B's far side (along n) is behind A's near side
      const float depth = glm::dot(support(b, pb, n), n) - glm::dot(support(a, pa, -n), n);
      if (depth < best) {
        best = depth;
        bestDir = n;
      }
    }
  }
  Separation out;
  out.normal = bestDir;
  out.distance = -best;
  out.pointB = support(b, pb, bestDir);
  out.pointA = support(a, pa, -bestDir);
  return out;
}

// ---- rays against the simple shapes, in the shape's own space

std::optional<RayHit> raySphere(const glm::vec3& o, const glm::vec3& d, float maxDistance, float radius) {
  const float c = glm::dot(o, o) - radius * radius;
  if (c <= 0.0f) return RayHit{0.0f, o, -d, true};
  const float b = glm::dot(o, d);
  const float disc = b * b - c;
  if (disc < 0.0f) return std::nullopt;
  const float t = -b - std::sqrt(disc);
  if (t < 0.0f || t > maxDistance) return std::nullopt;
  const glm::vec3 p = o + d * t;
  return RayHit{t, p, radius > kTiny ? p / radius : -d, false};
}

std::optional<RayHit> rayBox(const glm::vec3& o, const glm::vec3& d, float maxDistance, const glm::vec3& half) {
  if (std::abs(o.x) <= half.x && std::abs(o.y) <= half.y && std::abs(o.z) <= half.z) return RayHit{0.0f, o, -d, true};
  float tmin = 0.0f, tmax = maxDistance;
  int axis = -1;
  float sign = 0.0f;
  for (int i = 0; i < 3; ++i) {
    if (std::abs(d[i]) < 1e-9f) {
      if (std::abs(o[i]) > half[i]) return std::nullopt;
      continue;
    }
    const float inv = 1.0f / d[i];
    float t1 = (-half[i] - o[i]) * inv, t2 = (half[i] - o[i]) * inv;
    float s = -1.0f;  // coming in through the low side: the surface faces -axis
    if (t1 > t2) {
      std::swap(t1, t2);
      s = 1.0f;
    }
    if (t1 > tmin) {
      tmin = t1;
      axis = i;
      sign = s;
    }
    tmax = std::min(tmax, t2);
    if (tmin > tmax) return std::nullopt;
  }
  if (axis < 0) return std::nullopt;
  glm::vec3 n{0.0f};
  n[axis] = sign;
  return RayHit{tmin, o + d * tmin, n, false};
}

std::optional<RayHit> rayCapsule(const glm::vec3& o, const glm::vec3& d, float maxDistance, float radius, float halfHeight) {
  const float h = std::max(0.0f, halfHeight - radius);
  // inside already?
  const glm::vec3 onAxis{0.0f, std::clamp(o.y, -h, h), 0.0f};
  if (glm::dot(o - onAxis, o - onAxis) <= radius * radius) return RayHit{0.0f, o, -d, true};
  std::optional<RayHit> best;
  auto take = [&](const std::optional<RayHit>& hit) {
    if (hit && (!best || hit->distance < best->distance)) best = hit;
  };
  // the straight part
  const float a = d.x * d.x + d.z * d.z;
  if (a > 1e-12f) {
    const float b = o.x * d.x + o.z * d.z;
    const float c = o.x * o.x + o.z * o.z - radius * radius;
    const float disc = b * b - a * c;
    if (disc >= 0.0f) {
      const float t = (-b - std::sqrt(disc)) / a;
      const float y = o.y + d.y * t;
      if (t >= 0.0f && t <= maxDistance && std::abs(y) <= h) {
        const glm::vec3 p = o + d * t;
        take(RayHit{t, p, glm::vec3{p.x, 0.0f, p.z} / std::max(radius, kTiny), false});
      }
    }
  }
  // the round ends
  for (float end : {h, -h}) {
    const glm::vec3 c{0.0f, end, 0.0f};
    if (auto hit = raySphere(o - c, d, maxDistance, radius)) {
      if (hit->startInside) continue;
      const float y = hit->point.y + end;
      if ((end > 0.0f && y >= h) || (end < 0.0f && y <= -h) || h == 0.0f) take(RayHit{hit->distance, hit->point + c, hit->normal, false});
    }
  }
  return best;
}

void addCircle(std::vector<glm::vec3>& out, const Pose& p, glm::vec3 center, glm::vec3 ax, glm::vec3 ay, float from, float to, int segments) {
  glm::vec3 prev{0.0f};
  for (int i = 0; i <= segments; ++i) {
    const float t = from + (to - from) * static_cast<float>(i) / static_cast<float>(segments);
    const glm::vec3 local = center + ax * std::cos(t) + ay * std::sin(t);
    const glm::vec3 world = p.position + p.basis * local;
    if (i > 0) {
      out.push_back(prev);
      out.push_back(world);
    }
    prev = world;
  }
}

void addLine(std::vector<glm::vec3>& out, const Pose& p, glm::vec3 a, glm::vec3 b) {
  out.push_back(p.position + p.basis * a);
  out.push_back(p.position + p.basis * b);
}

}  // namespace

// ---------------------------------------------------------------- shapes

Shape Shape::sphere(float radius) {
  Shape s;
  s.type = Type::Sphere;
  s.radius = std::max(0.0f, radius);
  return s;
}
Shape Shape::box(glm::vec3 halfExtents) {
  Shape s;
  s.type = Type::Box;
  s.half = glm::max(halfExtents, glm::vec3{0.0f});
  return s;
}
Shape Shape::capsule(float radius, float halfHeight) {
  Shape s;
  s.type = Type::Capsule;
  s.radius = std::max(0.0f, radius);
  s.halfHeight = std::max(s.radius, halfHeight);  // never shorter than a ball
  return s;
}
Shape Shape::cylinder(float radiusX, float radiusZ, float halfHeight) {
  Shape s;
  s.type = Type::Cylinder;
  s.half = {std::max(0.0f, radiusX), 0.0f, std::max(0.0f, radiusZ)};
  s.halfHeight = std::max(0.0f, halfHeight);
  return s;
}
Shape Shape::cone(float radiusX, float radiusZ, float halfHeight) {
  Shape s = cylinder(radiusX, radiusZ, halfHeight);
  s.type = Type::Cone;
  return s;
}
Shape Shape::ellipsoid(glm::vec3 radii) {
  Shape s;
  s.type = Type::Ellipsoid;
  s.half = glm::max(radii, glm::vec3{0.0f});
  return s;
}
Shape Shape::convex(std::vector<glm::vec3> corners) {
  Shape s;
  s.type = Type::Convex;
  s.points = std::move(corners);
  return s;
}

glm::vec3 support(const Shape& s, const Pose& p, glm::vec3 direction) {
  const float len = glm::length(direction);
  const glm::vec3 d = len > 1e-12f ? direction / len : glm::vec3{0.0f, 1.0f, 0.0f};
  return coreSupport(s, p, d) + d * marginOf(s);
}

Aabb bounds(const Shape& s, const Pose& p) {
  Aabb box;
  for (int i = 0; i < 3; ++i) {
    glm::vec3 d{0.0f};
    d[i] = 1.0f;
    box.max[i] = support(s, p, d)[i];
    box.min[i] = support(s, p, -d)[i];
  }
  return box;
}

Separation separation(const Shape& a, const Pose& pa, const Shape& b, const Pose& pb, bool planar) {
  const GjkOut g = gjk(a, pa, b, pb);
  if (!g.overlap && g.distance > 1e-5f) {
    const float ma = marginOf(a), mb = marginOf(b);
    Separation out;
    out.normal = (g.pointA - g.pointB) / g.distance;
    out.distance = g.distance - ma - mb;
    out.pointA = g.pointA - out.normal * ma;
    out.pointB = g.pointB + out.normal * mb;
    return out;
  }
  return deepSeparation(a, pa, b, pb, planar);
}

bool overlaps(const Shape& a, const Pose& pa, const Shape& b, const Pose& pb, bool planar) {
  return separation(a, pa, b, pb, planar).distance <= 0.0f;
}

std::optional<SweepHit> sweep(const Shape& a, const Pose& pa, glm::vec3 delta, const Shape& b, const Pose& pb, bool planar) {
  Pose cur = pa;
  Separation s = separation(a, cur, b, pb, planar);
  if (s.distance <= 0.0f) {
    // inside already: a hit at the start, unless the move leads out
    if (glm::dot(delta, s.normal) > 0.0f) return std::nullopt;
    return SweepHit{0.0f, s.pointB, s.normal, s.distance < -kSkin};
  }
  if (glm::dot(delta, delta) < 1e-18f) return std::nullopt;
  float t = 0.0f;
  for (int i = 0; i < 64; ++i) {
    const float closing = -glm::dot(delta, s.normal);  // how much of the gap one whole move closes
    if (s.distance <= kSkin) {
      if (closing <= 0.0f) return std::nullopt;  // touching, but sliding along or away
      return SweepHit{t, s.pointB, s.normal, false};
    }
    if (closing <= 1e-9f) return std::nullopt;
    // the gap along the normal is never larger than the real gap, so this step cannot pass through
    t += (s.distance - kSkin * 0.5f) / closing;
    if (t > 1.0f) return std::nullopt;
    cur.position = pa.position + delta * t;
    s = separation(a, cur, b, pb, planar);
    if (s.distance <= 0.0f) return SweepHit{t, s.pointB, s.normal, false};
  }
  if (s.distance <= kSkin * 10.0f) return SweepHit{t, s.pointB, s.normal, false};
  return std::nullopt;
}

std::optional<RayHit> raycast(glm::vec3 origin, glm::vec3 direction, float maxDistance, const Shape& s, const Pose& p) {
  if (maxDistance <= 0.0f) return std::nullopt;
  const glm::mat3 inv = glm::transpose(p.basis);
  const glm::vec3 o = inv * (origin - p.position), d = inv * direction;
  std::optional<RayHit> local;
  switch (s.type) {
    case Shape::Type::Sphere: local = raySphere(o, d, maxDistance, s.radius); break;
    case Shape::Type::Box: local = rayBox(o, d, maxDistance, s.half); break;
    case Shape::Type::Capsule: local = rayCapsule(o, d, maxDistance, s.radius, s.halfHeight); break;
    default: {
      // the other shapes: move a point along the ray until it touches
      const auto hit = sweep(Shape::sphere(0.0f), Pose{origin, glm::mat3{1.0f}}, direction * maxDistance, s, p);
      if (!hit) return std::nullopt;
      RayHit out;
      out.distance = hit->time * maxDistance;
      out.point = origin + direction * out.distance;
      out.normal = hit->normal;
      out.startInside = hit->startPenetrating || hit->time <= 0.0f;
      if (out.startInside) out.normal = -direction;
      return out;
    }
  }
  if (!local) return std::nullopt;
  local->point = p.position + p.basis * local->point;
  local->normal = p.basis * local->normal;
  return local;
}

std::vector<glm::vec3> wireframe(const Shape& s, const Pose& p, int segments) {
  std::vector<glm::vec3> out;
  constexpr float kPi = 3.14159265358979f;
  const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1}, O{0.0f};
  switch (s.type) {
    case Shape::Type::Sphere:
      addCircle(out, p, O, X * s.radius, Y * s.radius, 0.0f, 2.0f * kPi, segments);
      addCircle(out, p, O, X * s.radius, Z * s.radius, 0.0f, 2.0f * kPi, segments);
      addCircle(out, p, O, Z * s.radius, Y * s.radius, 0.0f, 2.0f * kPi, segments);
      break;
    case Shape::Type::Ellipsoid:
      addCircle(out, p, O, X * s.half.x, Y * s.half.y, 0.0f, 2.0f * kPi, segments);
      addCircle(out, p, O, X * s.half.x, Z * s.half.z, 0.0f, 2.0f * kPi, segments);
      addCircle(out, p, O, Z * s.half.z, Y * s.half.y, 0.0f, 2.0f * kPi, segments);
      break;
    case Shape::Type::Box: {
      const glm::vec3 h = s.half;
      for (float a : {-1.0f, 1.0f}) {
        for (float b : {-1.0f, 1.0f}) {
          addLine(out, p, {-h.x, a * h.y, b * h.z}, {h.x, a * h.y, b * h.z});
          addLine(out, p, {a * h.x, -h.y, b * h.z}, {a * h.x, h.y, b * h.z});
          addLine(out, p, {a * h.x, b * h.y, -h.z}, {a * h.x, b * h.y, h.z});
        }
      }
      break;
    }
    case Shape::Type::Capsule: {
      const float r = s.radius, h = std::max(0.0f, s.halfHeight - s.radius);
      for (float end : {h, -h}) addCircle(out, p, Y * end, X * r, Z * r, 0.0f, 2.0f * kPi, segments);
      for (const glm::vec3& side : {X, -X, Z, -Z}) addLine(out, p, side * r + Y * h, side * r - Y * h);
      const int half = std::max(2, segments / 2);
      addCircle(out, p, Y * h, X * r, Y * r, 0.0f, kPi, half);
      addCircle(out, p, Y * h, Z * r, Y * r, 0.0f, kPi, half);
      addCircle(out, p, -Y * h, X * r, -Y * r, 0.0f, kPi, half);
      addCircle(out, p, -Y * h, Z * r, -Y * r, 0.0f, kPi, half);
      break;
    }
    case Shape::Type::Cylinder:
      for (float end : {s.halfHeight, -s.halfHeight}) addCircle(out, p, Y * end, X * s.half.x, Z * s.half.z, 0.0f, 2.0f * kPi, segments);
      for (const glm::vec3& side : {X * s.half.x, -X * s.half.x, Z * s.half.z, -Z * s.half.z})
        addLine(out, p, side + Y * s.halfHeight, side - Y * s.halfHeight);
      break;
    case Shape::Type::Cone:
      addCircle(out, p, -Y * s.halfHeight, X * s.half.x, Z * s.half.z, 0.0f, 2.0f * kPi, segments);
      for (const glm::vec3& side : {X * s.half.x, -X * s.half.x, Z * s.half.z, -Z * s.half.z})
        addLine(out, p, side - Y * s.halfHeight, Y * s.halfHeight);
      break;
    case Shape::Type::Convex: {
      // An edge of the solid lies in two of its faces; a line across a face lies in only one.
      const std::size_t n = s.points.size();
      for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
          glm::vec3 firstNormal{0.0f};
          int planes = 0;
          for (std::size_t k = 0; k < n && planes < 2; ++k) {
            if (k == i || k == j) continue;
            glm::vec3 nrm = glm::cross(s.points[j] - s.points[i], s.points[k] - s.points[i]);
            const float len = glm::length(nrm);
            if (len < 1e-8f) continue;
            nrm /= len;
            float lo = 0.0f, hi = 0.0f;
            for (const glm::vec3& q : s.points) {
              const float side = glm::dot(q - s.points[i], nrm);
              lo = std::min(lo, side);
              hi = std::max(hi, side);
            }
            if (lo < -1e-5f && hi > 1e-5f) continue;  // points on both sides: not a face
            if (planes == 0) {
              firstNormal = nrm;
              planes = 1;
            } else if (std::abs(glm::dot(firstNormal, nrm)) < 0.9999f) {
              planes = 2;
            }
          }
          if (planes == 2) addLine(out, p, s.points[i], s.points[j]);
        }
      }
      break;
    }
  }
  return out;
}

}  // namespace devibe::collision
