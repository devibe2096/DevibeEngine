#pragma once
// Controllers through SDL3's gamepad API: Xbox, PlayStation (DualShock 4 / DualSense),
// Switch Pro, Joy-Con, Steam Controller, and most others SDL knows about.
// Plugged in / pulled out while the game runs is handled.

#include <memory>
#include <string>

#include "devibe/input/actions.h"

namespace devibe::input {

// nullptr (and *error filled) if SDL3 is not built in or could not start.
std::unique_ptr<InputBackend> createSdlGamepadBackend(std::string* error = nullptr);

}  // namespace devibe::input
