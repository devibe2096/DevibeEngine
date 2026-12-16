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
  bool decorated = true;  // false: no title bar or border (used for the splash screen)
  bool centered = false;  // put the window in the middle of the main screen
  bool resizable = true;  // false: the edges cannot be dragged (packaged games can ask for this)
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

  // The picture shown in the title bar and task bar (RGBA, rows top to bottom).
  void setIcon(int width, int height, const unsigned char* rgba);
  void setDecorated(bool decorated);
  void setTitle(const char* utf8);
  void setSize(int width, int height);
  void centerOnScreen();
  void show();
  void focus();
  // The whole main screen without a border (and back to the window as it was).
  void setFullscreen(bool fullscreen);
  bool fullscreen() const;

  void* nativeHandle() const;                   // GLFWwindow*
  ProcAddressLoader graphicsProcLoader() const;  // for the OpenGL backend

 private:
  Window() = default;
  struct Impl;
  std::unique_ptr<Impl> impl_;
  Input input_;
};

}  // namespace devibe::platform
