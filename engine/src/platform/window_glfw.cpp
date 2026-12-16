#include <algorithm>
#include <cstdio>

#include <GLFW/glfw3.h>

#include "devibe/platform/window.h"

namespace devibe::platform {
namespace {

int g_glfwUsers = 0;

void onGlfwError(int code, const char* message) {
  std::fprintf(stderr, "[GLFW] error %d: %s\n", code, message);
}

struct KeyMap {
  Key key;
  int glfwKey;
};

constexpr KeyMap kKeyMap[] = {
    {Key::A, GLFW_KEY_A}, {Key::B, GLFW_KEY_B}, {Key::C, GLFW_KEY_C}, {Key::D, GLFW_KEY_D}, {Key::E, GLFW_KEY_E},
    {Key::F, GLFW_KEY_F}, {Key::G, GLFW_KEY_G}, {Key::H, GLFW_KEY_H}, {Key::I, GLFW_KEY_I}, {Key::J, GLFW_KEY_J},
    {Key::K, GLFW_KEY_K}, {Key::L, GLFW_KEY_L}, {Key::M, GLFW_KEY_M}, {Key::N, GLFW_KEY_N}, {Key::O, GLFW_KEY_O},
    {Key::P, GLFW_KEY_P}, {Key::Q, GLFW_KEY_Q}, {Key::R, GLFW_KEY_R}, {Key::S, GLFW_KEY_S}, {Key::T, GLFW_KEY_T},
    {Key::U, GLFW_KEY_U}, {Key::V, GLFW_KEY_V}, {Key::W, GLFW_KEY_W}, {Key::X, GLFW_KEY_X}, {Key::Y, GLFW_KEY_Y},
    {Key::Z, GLFW_KEY_Z},
    {Key::Num0, GLFW_KEY_0}, {Key::Num1, GLFW_KEY_1}, {Key::Num2, GLFW_KEY_2}, {Key::Num3, GLFW_KEY_3},
    {Key::Num4, GLFW_KEY_4}, {Key::Num5, GLFW_KEY_5}, {Key::Num6, GLFW_KEY_6}, {Key::Num7, GLFW_KEY_7},
    {Key::Num8, GLFW_KEY_8}, {Key::Num9, GLFW_KEY_9},
    {Key::Up, GLFW_KEY_UP}, {Key::Down, GLFW_KEY_DOWN}, {Key::Left, GLFW_KEY_LEFT}, {Key::Right, GLFW_KEY_RIGHT},
    {Key::LeftShift, GLFW_KEY_LEFT_SHIFT}, {Key::LeftCtrl, GLFW_KEY_LEFT_CONTROL}, {Key::LeftAlt, GLFW_KEY_LEFT_ALT},
    {Key::Space, GLFW_KEY_SPACE}, {Key::Enter, GLFW_KEY_ENTER}, {Key::Escape, GLFW_KEY_ESCAPE},
    {Key::Tab, GLFW_KEY_TAB}, {Key::Backspace, GLFW_KEY_BACKSPACE}, {Key::Delete, GLFW_KEY_DELETE},
    {Key::Insert, GLFW_KEY_INSERT}, {Key::Home, GLFW_KEY_HOME}, {Key::End, GLFW_KEY_END},
    {Key::PageUp, GLFW_KEY_PAGE_UP}, {Key::PageDown, GLFW_KEY_PAGE_DOWN},
    {Key::F1, GLFW_KEY_F1}, {Key::F2, GLFW_KEY_F2}, {Key::F3, GLFW_KEY_F3}, {Key::F4, GLFW_KEY_F4},
    {Key::F5, GLFW_KEY_F5}, {Key::F6, GLFW_KEY_F6}, {Key::F7, GLFW_KEY_F7}, {Key::F8, GLFW_KEY_F8},
    {Key::F9, GLFW_KEY_F9}, {Key::F10, GLFW_KEY_F10}, {Key::F11, GLFW_KEY_F11}, {Key::F12, GLFW_KEY_F12},
};

}  // namespace

struct Window::Impl {
  GLFWwindow* handle = nullptr;
  float pendingScroll = 0.0f;
  std::u32string pendingText;
  bool fullscreen = false;
  int windowedX = 0, windowedY = 0, windowedW = 1280, windowedH = 720;  // where the window was before full screen
};

std::unique_ptr<Window> Window::create(const WindowDesc& desc) {
  glfwSetErrorCallback(onGlfwError);
  if (g_glfwUsers == 0 && !glfwInit()) return nullptr;
  ++g_glfwUsers;

  // The OpenGL backend needs a 3.3 core context. (A future non-GL backend would ask for
  // GLFW_NO_API here instead.)
  glfwDefaultWindowHints();
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);  // required on macOS
  glfwWindowHint(GLFW_VISIBLE, desc.visible ? GLFW_TRUE : GLFW_FALSE);
  glfwWindowHint(GLFW_SAMPLES, 4);
  glfwWindowHint(GLFW_DECORATED, desc.decorated ? GLFW_TRUE : GLFW_FALSE);
  glfwWindowHint(GLFW_RESIZABLE, desc.resizable ? GLFW_TRUE : GLFW_FALSE);

  GLFWwindow* handle = glfwCreateWindow(desc.width, desc.height, desc.title, nullptr, nullptr);
  if (!handle) {
    if (--g_glfwUsers == 0) glfwTerminate();
    return nullptr;
  }
  if (desc.centered) {
    if (const GLFWvidmode* mode = glfwGetVideoMode(glfwGetPrimaryMonitor())) {
      glfwSetWindowPos(handle, (mode->width - desc.width) / 2, (mode->height - desc.height) / 2);
    }
  }
  glfwMakeContextCurrent(handle);
  glfwSwapInterval(desc.vsync ? 1 : 0);

  std::unique_ptr<Window> window(new Window());
  window->impl_ = std::make_unique<Impl>();
  window->impl_->handle = handle;
  glfwSetWindowUserPointer(handle, window->impl_.get());
  glfwSetScrollCallback(handle, [](GLFWwindow* w, double, double dy) {
    static_cast<Impl*>(glfwGetWindowUserPointer(w))->pendingScroll += static_cast<float>(dy);
  });
  glfwSetCharCallback(handle, [](GLFWwindow* w, unsigned int codepoint) {
    static_cast<Impl*>(glfwGetWindowUserPointer(w))->pendingText += static_cast<char32_t>(codepoint);
  });
  return window;
}

Window::~Window() {
  if (impl_ && impl_->handle) {
    glfwDestroyWindow(impl_->handle);
    if (--g_glfwUsers == 0) glfwTerminate();
  }
}

bool Window::shouldClose() const { return glfwWindowShouldClose(impl_->handle) != 0; }
void Window::requestClose() { glfwSetWindowShouldClose(impl_->handle, GLFW_TRUE); }

void Window::pollEvents() {
  input_.nextFrame();
  glfwPollEvents();
  for (const KeyMap& m : kKeyMap) {
    input_.setDown(m.key, glfwGetKey(impl_->handle, m.glfwKey) == GLFW_PRESS);
  }
  // Right Ctrl / Shift count as the left ones (one "Ctrl" for shortcuts).
  if (glfwGetKey(impl_->handle, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS) input_.setDown(Key::LeftCtrl, true);
  if (glfwGetKey(impl_->handle, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS) input_.setDown(Key::LeftShift, true);
  if (glfwGetKey(impl_->handle, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS) input_.setDown(Key::LeftAlt, true);
  if (glfwGetKey(impl_->handle, GLFW_KEY_BACKSPACE) == GLFW_PRESS) input_.setDown(Key::Delete, true);
  input_.setMouseDown(MouseButton::Left, glfwGetMouseButton(impl_->handle, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
  input_.setMouseDown(MouseButton::Right, glfwGetMouseButton(impl_->handle, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
  input_.setMouseDown(MouseButton::Middle, glfwGetMouseButton(impl_->handle, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS);
  double mx = 0.0, my = 0.0;
  glfwGetCursorPos(impl_->handle, &mx, &my);
  input_.setMousePosition(static_cast<float>(mx), static_cast<float>(my));
  int ww = 0, wh = 0;
  glfwGetWindowSize(impl_->handle, &ww, &wh);
  input_.setWindowSize(static_cast<float>(ww), static_cast<float>(wh));
  input_.addScroll(impl_->pendingScroll);
  impl_->pendingScroll = 0.0f;
  for (char32_t c : impl_->pendingText) input_.addTypedChar(c);
  impl_->pendingText.clear();
  if (glfwGetKey(impl_->handle, GLFW_KEY_KP_ENTER) == GLFW_PRESS) input_.setDown(Key::Enter, true);
}

void Window::swapBuffers() { glfwSwapBuffers(impl_->handle); }

int Window::framebufferWidth() const {
  int w = 0, h = 0;
  glfwGetFramebufferSize(impl_->handle, &w, &h);
  return w;
}

int Window::framebufferHeight() const {
  int w = 0, h = 0;
  glfwGetFramebufferSize(impl_->handle, &w, &h);
  return h;
}

double Window::timeSeconds() const { return glfwGetTime(); }

void Window::setIcon(int width, int height, const unsigned char* rgba) {
#if defined(__APPLE__)
  (void)width, (void)height, (void)rgba;  // macOS windows have no icon; the app bundle's icon is used
#else
  GLFWimage image{width, height, const_cast<unsigned char*>(rgba)};
  glfwSetWindowIcon(impl_->handle, 1, &image);
#endif
}
void Window::setDecorated(bool decorated) {
  glfwSetWindowAttrib(impl_->handle, GLFW_DECORATED, decorated ? GLFW_TRUE : GLFW_FALSE);
}
void Window::setTitle(const char* utf8) { glfwSetWindowTitle(impl_->handle, utf8); }
void Window::setSize(int width, int height) { glfwSetWindowSize(impl_->handle, width, height); }
void Window::centerOnScreen() {
  const GLFWvidmode* mode = glfwGetVideoMode(glfwGetPrimaryMonitor());
  if (!mode) return;
  int w = 0, h = 0, left = 0, top = 0, right = 0, bottom = 0;
  glfwGetWindowSize(impl_->handle, &w, &h);
  glfwGetWindowFrameSize(impl_->handle, &left, &top, &right, &bottom);
  glfwSetWindowPos(impl_->handle, (mode->width - w) / 2, std::max(top, (mode->height - h - top) / 2 + top));
}
void Window::show() { glfwShowWindow(impl_->handle); }
void Window::focus() { glfwFocusWindow(impl_->handle); }

void Window::setFullscreen(bool fullscreen) {
  if (fullscreen == impl_->fullscreen) return;
  GLFWmonitor* monitor = glfwGetPrimaryMonitor();
  const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
  if (!mode) return;
  if (fullscreen) {
    glfwGetWindowPos(impl_->handle, &impl_->windowedX, &impl_->windowedY);
    glfwGetWindowSize(impl_->handle, &impl_->windowedW, &impl_->windowedH);
    // the screen's own size and rate: nothing flickers and Alt+Tab stays quick
    glfwSetWindowMonitor(impl_->handle, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
  } else {
    glfwSetWindowMonitor(impl_->handle, nullptr, impl_->windowedX, impl_->windowedY, impl_->windowedW, impl_->windowedH, 0);
  }
  impl_->fullscreen = fullscreen;
}
bool Window::fullscreen() const { return impl_->fullscreen; }

void* Window::nativeHandle() const { return impl_->handle; }

Window::ProcAddressLoader Window::graphicsProcLoader() const {
  return [](const char* name) -> void* { return reinterpret_cast<void*>(glfwGetProcAddress(name)); };
}

}  // namespace devibe::platform
