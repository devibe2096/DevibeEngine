#include "devibe/input/gamepad_sdl.h"

#if defined(DEVIBE_HAS_SDL3)
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <map>

namespace devibe::input {
namespace {

PadType typeOf(SDL_Gamepad* pad) {
  switch (SDL_GetGamepadType(pad)) {
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE: return PadType::Xbox;
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5: return PadType::PlayStation;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: return PadType::SwitchPro;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return PadType::SwitchJoyCon;
    case SDL_GAMEPAD_TYPE_STANDARD: return PadType::Other;
    default: break;
  }
  return PadType::Other;
}

// SDL3's gamepad buttons and axes are positional, in the same order as ours.
static_assert(SDL_GAMEPAD_BUTTON_SOUTH == 0 && SDL_GAMEPAD_BUTTON_EAST == 1 && SDL_GAMEPAD_BUTTON_WEST == 2 &&
              SDL_GAMEPAD_BUTTON_NORTH == 3 && SDL_GAMEPAD_BUTTON_DPAD_RIGHT == 14 && SDL_GAMEPAD_BUTTON_MISC1 == 15);
static_assert(SDL_GAMEPAD_AXIS_LEFTX == 0 && SDL_GAMEPAD_AXIS_RIGHT_TRIGGER == 5);

class SdlGamepadBackend final : public InputBackend {
 public:
  bool init(std::string* error) {
    // keep reading controllers when the window is not in front (handy while developing)
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
      if (error) *error = std::string("SDL3 のコントローラー機能を始められませんでした: ") + SDL_GetError();
      return false;
    }
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
      for (int i = 0; i < count; ++i) open(ids[i]);
      SDL_free(ids);
    }
    return true;
  }

  ~SdlGamepadBackend() override {
    for (auto& [id, slot] : slots_) SDL_CloseGamepad(slot.pad);
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
  }

  const char* name() const override { return "SDL3 gamepad"; }

  void poll(InputFrame& frame) override {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_GAMEPAD_ADDED) open(e.gdevice.which);
      if (e.type == SDL_EVENT_GAMEPAD_REMOVED) close(e.gdevice.which);
    }
    SDL_UpdateGamepads();
    for (auto& [id, slot] : slots_) {
      if (slot.index < 0 || slot.index >= InputFrame::kMaxPads) continue;
      PadState& p = frame.pads[static_cast<std::size_t>(slot.index)];
      p.connected = true;
      p.type = slot.type;
      p.name = slot.name;
      for (int b = 0; b < static_cast<int>(PadButton::Count); ++b)
        p.buttons[static_cast<std::size_t>(b)] = SDL_GetGamepadButton(slot.pad, static_cast<SDL_GamepadButton>(b));
      for (int a = 0; a < static_cast<int>(PadAxis::Count); ++a) {
        const float v = static_cast<float>(SDL_GetGamepadAxis(slot.pad, static_cast<SDL_GamepadAxis>(a))) / 32767.0f;
        p.axes[static_cast<std::size_t>(a)] = std::clamp(v, -1.0f, 1.0f);
      }
    }
  }

  void rumble(int pad, float low, float high, int ms) override {
    for (auto& [id, slot] : slots_) {
      if (slot.index == pad) {
        SDL_RumbleGamepad(slot.pad, static_cast<Uint16>(std::clamp(low, 0.0f, 1.0f) * 65535.0f),
                          static_cast<Uint16>(std::clamp(high, 0.0f, 1.0f) * 65535.0f), static_cast<Uint32>(ms));
      }
    }
  }

 private:
  struct Slot {
    SDL_Gamepad* pad = nullptr;
    int index = -1;
    PadType type = PadType::Unknown;
    std::string name;
  };
  std::map<SDL_JoystickID, Slot> slots_;

  void open(SDL_JoystickID id) {
    if (slots_.count(id)) return;
    SDL_Gamepad* pad = SDL_OpenGamepad(id);
    if (!pad) return;
    Slot s;
    s.pad = pad;
    s.type = typeOf(pad);
    const char* n = SDL_GetGamepadName(pad);
    s.name = n ? n : "Gamepad";
    for (int i = 0; i < InputFrame::kMaxPads; ++i) {  // lowest free slot = player number
      bool used = false;
      for (auto& [oid, o] : slots_) used = used || o.index == i;
      if (!used) {
        s.index = i;
        break;
      }
    }
    std::printf("[Input] controller %d connected: %s (%s)\n", s.index + 1, s.name.c_str(), padTypeName(s.type));
    slots_[id] = s;
  }

  void close(SDL_JoystickID id) {
    auto it = slots_.find(id);
    if (it == slots_.end()) return;
    std::printf("[Input] controller %d removed: %s\n", it->second.index + 1, it->second.name.c_str());
    SDL_CloseGamepad(it->second.pad);
    slots_.erase(it);
  }
};

}  // namespace

std::unique_ptr<InputBackend> createSdlGamepadBackend(std::string* error) {
  auto b = std::make_unique<SdlGamepadBackend>();
  if (!b->init(error)) return nullptr;
  return b;
}

}  // namespace devibe::input

#else

namespace devibe::input {
std::unique_ptr<InputBackend> createSdlGamepadBackend(std::string* error) {
  if (error) *error = "SDL3 なしでビルドされています（DEVIBE_WITH_SDL3=OFF）。";
  return nullptr;
}
}  // namespace devibe::input

#endif
