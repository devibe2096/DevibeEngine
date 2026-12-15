#pragma once
// Where nodes are: 3D (Node3D: position / rotation_degrees / scale) and 2D (Node2D: pixels).
// Like Godot, a node's transform is relative to the nearest parent of the same family; a node of
// another family in between (a plain Node) passes its parent's transform through.

#include <glm/glm.hpp>

#include "devibe/nodes/node.h"

namespace devibe::nodes {

// ---- 3D (Y up, meters, degrees; rotation order Y then X then Z like Godot's default YXZ)
glm::mat4 localTransform3D(const Node& n);
glm::mat4 globalTransform3D(const Node& n);
glm::mat4 parentTransform3D(const Node& n);  // identity at the top
// Sets position / rotation_degrees / scale so that the node ends up at this world transform.
void setGlobalTransform3D(Node& n, const glm::mat4& world);
void setGlobalPosition3D(Node& n, glm::vec3 p);
glm::vec3 globalPosition3D(const Node& n);

struct Decomposed3D {
  glm::vec3 position{0.0f};
  glm::vec3 rotationDeg{0.0f};
  glm::vec3 scale{1.0f};
};
Decomposed3D decompose3D(const glm::mat4& m);
glm::mat4 compose3D(glm::vec3 position, glm::vec3 rotationDeg, glm::vec3 scale);

// ---- 2D (pixels, y down, degrees clockwise on screen)
glm::mat3 localTransform2D(const Node& n);
glm::mat3 globalTransform2D(const Node& n);
glm::vec2 globalPosition2D(const Node& n);
void setGlobalPosition2D(Node& n, glm::vec2 p);
glm::vec2 apply2D(const glm::mat3& m, glm::vec2 p);

// A node is shown only when it and all its parents have visible = true.
bool isVisibleInTree(const Node& n);

}  // namespace devibe::nodes
