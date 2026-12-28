// fpvDESK: what draws the window. OpenGL 3.2 everywhere; on Windows also Direct3D 11, which every Windows 10 and 11
// has even with no graphics driver installed (its software renderer, WARP). Without it a PC, a virtual machine or a
// remote desktop that offers no OpenGL 3.2 could not open the window at all.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
#include <string>

struct GLFWwindow;

namespace fpvdesk::gfx {
enum class Kind { OpenGL, Direct3D };

// The window and what draws in it; null if this way does not work here (why says what went wrong)
GLFWwindow *open(Kind k, int w, int h, const char *title, std::string &why);
void init_imgui(GLFWwindow *win);  // after ImGui::CreateContext
void new_frame();
void render(GLFWwindow *win);   // clears the window and draws ImGui's frame
void present(GLFWwindow *win);  // shows it, at the screen's pace
void shutdown(GLFWwindow *win);
Kind kind();

// A picture the size it was last given (RGBA). smooth: enlarged softly; else with square pixels up close
struct Texture {
  uint64_t id = 0;
  int w = 0, h = 0;
  explicit operator bool() const { return id != 0; }
};
void upload(Texture &t, const uint8_t *rgba, int w, int h, bool smooth);
bool read_pixels(int w, int h, uint8_t *rgb);  // the frame just drawn, bottom row first (tests only)
}  // namespace fpvdesk::gfx
