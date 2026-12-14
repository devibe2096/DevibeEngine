#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace devibe::platform {

// Every key a game may bind. Letters/digits are by position on a US layout.
#define DEVIBE_KEYS(KEY)                                                                          \
  KEY(A) KEY(B) KEY(C) KEY(D) KEY(E) KEY(F) KEY(G) KEY(H) KEY(I) KEY(J) KEY(K) KEY(L) KEY(M) KEY(N) KEY(O) KEY(P) KEY(Q) KEY(R) KEY(S) \
  KEY(T) KEY(U) KEY(V) KEY(W) KEY(X) KEY(Y) KEY(Z)                                                            \
  KEY(Num0) KEY(Num1) KEY(Num2) KEY(Num3) KEY(Num4) KEY(Num5) KEY(Num6) KEY(Num7) KEY(Num8) KEY(Num9)               \
  KEY(Up) KEY(Down) KEY(Left) KEY(Right)                                                                \
  KEY(LeftShift) KEY(LeftCtrl) KEY(LeftAlt) KEY(Space) KEY(Enter) KEY(Escape) KEY(Tab) KEY(Backspace) KEY(Delete)  \
  KEY(Insert) KEY(Home) KEY(End) KEY(PageUp) KEY(PageDown)                                                \
  KEY(F1) KEY(F2) KEY(F3) KEY(F4) KEY(F5) KEY(F6) KEY(F7) KEY(F8) KEY(F9) KEY(F10) KEY(F11) KEY(F12)

enum class Key : std::uint8_t {
#define DEVIBE_KEY_ENUM(name) name,
  DEVIBE_KEYS(DEVIBE_KEY_ENUM)
#undef DEVIBE_KEY_ENUM
  Count
};

// "Space", "W", "Num1" ... (the enum names). Used in input settings files.
const char* keyName(Key k);
bool keyFromName(std::string_view name, Key& out);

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
