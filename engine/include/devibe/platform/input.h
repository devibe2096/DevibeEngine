#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace devibe::platform {

enum class Key : std::uint8_t {
  W, A, S, D,
  Up, Down, Left, Right,
  Q, E,
  LeftShift, Space, Escape, F1,
  Count
};

// Keyboard / mouse wheel state for the current frame.
class Input {
 public:
  bool down(Key k) const { return current_[idx(k)]; }
  bool pressed(Key k) const { return current_[idx(k)] && !previous_[idx(k)]; }
  float scrollY() const { return scrollY_; }

  // Called by the window each frame (and by demos/tests to simulate keys).
  void nextFrame() {
    previous_ = current_;
    scrollY_ = 0.0f;
  }
  void setDown(Key k, bool isDown) { current_[idx(k)] = isDown; }
  void addScroll(float dy) { scrollY_ += dy; }

 private:
  static constexpr std::size_t kCount = static_cast<std::size_t>(Key::Count);
  static std::size_t idx(Key k) { return static_cast<std::size_t>(k); }

  std::array<bool, kCount> current_{};
  std::array<bool, kCount> previous_{};
  float scrollY_ = 0.0f;
};

}  // namespace devibe::platform
