#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace devibe::platform {

enum class Key : std::uint8_t {
  W, A, S, D,
  Up, Down, Left, Right,
  Q, E, R, F, Z, Y,
  LeftShift, LeftCtrl, Space, Escape, Tab, Delete, F1, F2, F3,
  Backspace, Enter,
  Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
  Count
};

enum class MouseButton : std::uint8_t { Left, Right, Middle, Count };

// Keyboard / mouse wheel state for the current frame.
class Input {
 public:
  bool down(Key k) const { return current_[idx(k)]; }
  bool pressed(Key k) const { return current_[idx(k)] && !previous_[idx(k)]; }
  float scrollY() const { return scrollY_; }

  bool mouseDown(MouseButton b) const { return mouse_[midx(b)]; }
  bool mousePressed(MouseButton b) const { return mouse_[midx(b)] && !mousePrev_[midx(b)]; }
  bool mouseReleased(MouseButton b) const { return !mouse_[midx(b)] && mousePrev_[midx(b)]; }
  // Mouse position in window pixels, (0,0) = top left.
  float mouseX() const { return mouseX_; }
  float mouseY() const { return mouseY_; }
  float windowWidth() const { return windowW_; }
  float windowHeight() const { return windowH_; }
  // Characters typed this frame (already composed by the OS / IME), for text fields.
  const std::u32string& typedText() const { return typed_; }

  // Called by the window each frame (and by demos/tests to simulate keys).
  void nextFrame() {
    previous_ = current_;
    mousePrev_ = mouse_;
    scrollY_ = 0.0f;
    typed_.clear();
  }
  void addTypedChar(char32_t c) { typed_ += c; }
  void setDown(Key k, bool isDown) { current_[idx(k)] = isDown; }
  void setMouseDown(MouseButton b, bool isDown) { mouse_[midx(b)] = isDown; }
  void setMousePosition(float x, float y) {
    mouseX_ = x;
    mouseY_ = y;
  }
  void setWindowSize(float w, float h) {
    windowW_ = w;
    windowH_ = h;
  }
  void addScroll(float dy) { scrollY_ += dy; }

 private:
  static constexpr std::size_t kCount = static_cast<std::size_t>(Key::Count);
  static constexpr std::size_t kMouseCount = static_cast<std::size_t>(MouseButton::Count);
  static std::size_t idx(Key k) { return static_cast<std::size_t>(k); }
  static std::size_t midx(MouseButton b) { return static_cast<std::size_t>(b); }

  std::array<bool, kCount> current_{};
  std::array<bool, kCount> previous_{};
  std::array<bool, kMouseCount> mouse_{};
  std::array<bool, kMouseCount> mousePrev_{};
  float scrollY_ = 0.0f;
  std::u32string typed_;
  float mouseX_ = 0.0f, mouseY_ = 0.0f;
  float windowW_ = 1.0f, windowH_ = 1.0f;
};

}  // namespace devibe::platform
