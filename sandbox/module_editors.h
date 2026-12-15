#pragma once
// Editor screens that belong to optional modules. Each module has its own file
// (sandbox/<module>_editor.cpp) whose body is inside `#if DEVIBE_MODULE_<NAME>`; the rest of the
// editor reaches them only through modules.h (docs/modules.md).

#include <string>

#include "devibe/nodes/node.h"

namespace sandbox_modules::detail {

#if DEVIBE_MODULE_COLLISION
// The answers per channel under a node's properties (Unreal: Details > Collision). True = an edit finished.
bool collisionInspector(devibe::nodes::Node& node, bool ja);
// Project settings > Collision: channels and presets, saved to <project>/collision.json.
void collisionSettings(bool* open, bool ja, const std::string& projectDir);
#endif

#if DEVIBE_MODULE_PARTICLES
// For a particle system or emitter: play again from the start, and how many particles are alive.
bool particlesInspector(devibe::nodes::Node& node, const devibe::nodes::SceneTree& tree, bool ja);
#endif

}  // namespace sandbox_modules::detail
