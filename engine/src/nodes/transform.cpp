#include "devibe/nodes/transform.h"

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/euler_angles.hpp>

namespace devibe::nodes {

glm::mat4 compose3D(glm::vec3 position, glm::vec3 rotationDeg, glm::vec3 scale) {
  const glm::vec3 r = glm::radians(rotationDeg);
  glm::mat4 m = glm::translate(glm::mat4{1.0f}, position);
  m *= glm::eulerAngleYXZ(r.y, r.x, r.z);
  return glm::scale(m, scale);
}

Decomposed3D decompose3D(const glm::mat4& m) {
  Decomposed3D d;
  d.position = glm::vec3(m[3]);
  glm::vec3 c0(m[0]), c1(m[1]), c2(m[2]);
  d.scale = {glm::length(c0), glm::length(c1), glm::length(c2)};
  if (glm::dot(glm::cross(c0, c1), c2) < 0.0f) d.scale.x = -d.scale.x;  // mirrored
  for (int i = 0; i < 3; ++i)
    if (std::abs(d.scale[i]) < 1e-8f) d.scale[i] = 1e-8f;
  glm::mat4 rot{1.0f};
  rot[0] = glm::vec4(c0 / d.scale.x, 0.0f);
  rot[1] = glm::vec4(c1 / d.scale.y, 0.0f);
  rot[2] = glm::vec4(c2 / d.scale.z, 0.0f);
  float y = 0, x = 0, z = 0;
  glm::extractEulerAngleYXZ(rot, y, x, z);
  d.rotationDeg = glm::degrees(glm::vec3{x, y, z});
  // tidy tiny float noise so the inspector shows 0 instead of -0.000001
  for (int i = 0; i < 3; ++i) {
    if (std::abs(d.rotationDeg[i]) < 1e-4f) d.rotationDeg[i] = 0.0f;
    if (std::abs(d.position[i]) < 1e-6f) d.position[i] = 0.0f;
    if (std::abs(d.scale[i] - 1.0f) < 1e-6f) d.scale[i] = 1.0f;
  }
  return d;
}

glm::mat4 localTransform3D(const Node& n) {
  if (n.family() != Family::Spatial3D) return glm::mat4{1.0f};
  return compose3D(n.getVec3("position"), n.getVec3("rotation_degrees"), n.getVec3("scale"));
}

glm::mat4 parentTransform3D(const Node& n) {
  return n.parent() ? globalTransform3D(*n.parent()) : glm::mat4{1.0f};
}

glm::mat4 globalTransform3D(const Node& n) {
  glm::mat4 m = localTransform3D(n);
  for (const Node* p = n.parent(); p; p = p->parent())
    if (p->family() == Family::Spatial3D) m = localTransform3D(*p) * m;
  return m;
}

void setGlobalTransform3D(Node& n, const glm::mat4& world) {
  const Decomposed3D d = decompose3D(glm::inverse(parentTransform3D(n)) * world);
  n.set("position", d.position);
  n.set("rotation_degrees", d.rotationDeg);
  n.set("scale", d.scale);
}

void setGlobalPosition3D(Node& n, glm::vec3 p) {
  const glm::vec4 local = glm::inverse(parentTransform3D(n)) * glm::vec4(p, 1.0f);
  n.set("position", glm::vec3(local));
}

glm::vec3 globalPosition3D(const Node& n) { return glm::vec3(globalTransform3D(n)[3]); }

// ---------------------------------------------------------------- 2D

glm::mat3 localTransform2D(const Node& n) {
  if (!n.isA("Node2D")) return glm::mat3{1.0f};
  const glm::vec2 p = n.getVec2("position");
  const float a = glm::radians(n.getFloat("rotation_degrees"));
  const glm::vec2 s = n.getVec2("scale");
  const float c = std::cos(a), si = std::sin(a);
  // columns: x axis, y axis, translation (y down: positive angles turn clockwise on screen)
  return glm::mat3{glm::vec3{c * s.x, si * s.x, 0.0f}, glm::vec3{-si * s.y, c * s.y, 0.0f}, glm::vec3{p, 1.0f}};
}

glm::mat3 globalTransform2D(const Node& n) {
  glm::mat3 m = localTransform2D(n);
  for (const Node* p = n.parent(); p; p = p->parent())
    if (p->isA("Node2D")) m = localTransform2D(*p) * m;
  return m;
}

glm::vec2 apply2D(const glm::mat3& m, glm::vec2 p) { return glm::vec2(m * glm::vec3(p, 1.0f)); }

glm::vec2 globalPosition2D(const Node& n) { return glm::vec2(globalTransform2D(n)[2]); }

void setGlobalPosition2D(Node& n, glm::vec2 p) {
  glm::mat3 parent{1.0f};
  for (const Node* q = n.parent(); q; q = q->parent())
    if (q->isA("Node2D")) parent = localTransform2D(*q) * parent;
  n.set("position", apply2D(glm::inverse(parent), p));
}

bool isVisibleInTree(const Node& n) {
  for (const Node* p = &n; p; p = p->parent()) {
    if (ClassDB::instance().property(p->type(), "visible") && !p->getBool("visible")) return false;
  }
  return true;
}

}  // namespace devibe::nodes
