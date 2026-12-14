#pragma once
#include <memory>

#include "devibe/platform/input.h"

namespace devibe::platform {

struct WindowDesc {
  int width = 1280;
  int height = 720;
  const char* title = "Devibe Engine";
  bool visible = true;
  bool vsync = true;
};

// OS window + keyboard. Implemented with GLFW (Windows / Linux / macOS).
class Window {
 public:
  using ProcAddressLoader = void* (*)(const char* name);

  static std::unique_ptr<Window> create(const WindowDesc& desc);
  ~Window();
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;

  bool shouldClose() const;
  void requestClose();
  void pollEvents();  // updates input()
  void swapBuffers();

  int framebufferWidth() const;
  int framebufferHeight() const;
  double timeSeconds() const;

  Input& input() { return input_; }

  void* nativeHandle() const;                   // GLFWwindow*
  ProcAddressLoader graphicsProcLoader() const;  // for the OpenGL backend

 private:
  Window() = default;
  struct Impl;
  std::unique_ptr<Impl> impl_;
  Input input_;
};

}  // namespace devibe::platform
