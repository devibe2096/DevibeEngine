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
    {Key::W, GLFW_KEY_W},         {Key::A, GLFW_KEY_A},           {Key::S, GLFW_KEY_S},
    {Key::D, GLFW_KEY_D},         {Key::Up, GLFW_KEY_UP},         {Key::Down, GLFW_KEY_DOWN},
    {Key::Left, GLFW_KEY_LEFT},   {Key::Right, GLFW_KEY_RIGHT},   {Key::Q, GLFW_KEY_Q},
    {Key::E, GLFW_KEY_E},         {Key::R, GLFW_KEY_R},           {Key::F, GLFW_KEY_F},
    {Key::Z, GLFW_KEY_Z},         {Key::Y, GLFW_KEY_Y},
    {Key::LeftShift, GLFW_KEY_LEFT_SHIFT}, {Key::LeftCtrl, GLFW_KEY_LEFT_CONTROL},
    {Key::Space, GLFW_KEY_SPACE}, {Key::Escape, GLFW_KEY_ESCAPE}, {Key::Tab, GLFW_KEY_TAB},
    {Key::Delete, GLFW_KEY_DELETE}, {Key::F1, GLFW_KEY_F1},       {Key::F2, GLFW_KEY_F2}, {Key::F3, GLFW_KEY_F3},
    {Key::Backspace, GLFW_KEY_BACKSPACE}, {Key::Enter, GLFW_KEY_ENTER},
    {Key::Num1, GLFW_KEY_1}, {Key::Num2, GLFW_KEY_2}, {Key::Num3, GLFW_KEY_3},
    {Key::Num4, GLFW_KEY_4}, {Key::Num5, GLFW_KEY_5}, {Key::Num6, GLFW_KEY_6},
    {Key::Num7, GLFW_KEY_7}, {Key::Num8, GLFW_KEY_8}, {Key::Num9, GLFW_KEY_9},
};

}  // namespace

struct Window::Impl {
  GLFWwindow* handle = nullptr;
  float pendingScroll = 0.0f;
  std::u32string pendingText;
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

  GLFWwindow* handle = glfwCreateWindow(desc.width, desc.height, desc.title, nullptr, nullptr);
  if (!handle) {
    if (--g_glfwUsers == 0) glfwTerminate();
    return nullptr;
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

void* Window::nativeHandle() const { return impl_->handle; }

Window::ProcAddressLoader Window::graphicsProcLoader() const {
  return [](const char* name) -> void* { return reinterpret_cast<void*>(glfwGetProcAddress(name)); };
}

}  // namespace devibe::platform
