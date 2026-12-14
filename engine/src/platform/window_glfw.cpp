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
    {Key::E, GLFW_KEY_E},         {Key::LeftShift, GLFW_KEY_LEFT_SHIFT},
    {Key::Space, GLFW_KEY_SPACE}, {Key::Escape, GLFW_KEY_ESCAPE}, {Key::F1, GLFW_KEY_F1},
};

}  // namespace

struct Window::Impl {
  GLFWwindow* handle = nullptr;
  float pendingScroll = 0.0f;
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
  input_.addScroll(impl_->pendingScroll);
  impl_->pendingScroll = 0.0f;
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
