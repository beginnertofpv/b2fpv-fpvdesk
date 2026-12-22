// fpvDESK: see window_mode.h (the Mac's full screen and beep: window_mode_mac.mm).
// SPDX-License-Identifier: GPL-2.0-only
#include "window_mode.h"

#include <GLFW/glfw3.h>

#include <algorithm>

#include "log.h"

#if defined(__APPLE__)
#include <IOKit/pwr_mgt/IOPMLib.h>
#elif defined(_WIN32)
#include <windows.h>
#endif

namespace fpvdesk {

#if !defined(__APPLE__)
namespace {
int g_x = 100, g_y = 100, g_w = 1280, g_h = 800;  // the window as it was before full screen

// The display most of the window is on (a TV beside the laptop's own screen)
GLFWmonitor *monitor_of(GLFWwindow *w) {
  int wx, wy, ww, wh, n = 0;
  glfwGetWindowPos(w, &wx, &wy);
  glfwGetWindowSize(w, &ww, &wh);
  GLFWmonitor **all = glfwGetMonitors(&n), *best = glfwGetPrimaryMonitor();
  long most = 0;
  for (int i = 0; i < n; i++) {
    int mx, my;
    glfwGetMonitorPos(all[i], &mx, &my);
    const GLFWvidmode *m = glfwGetVideoMode(all[i]);
    if (!m) continue;
    const long ox = std::max(0, std::min(wx + ww, mx + m->width) - std::max(wx, mx));
    const long oy = std::max(0, std::min(wy + wh, my + m->height) - std::max(wy, my));
    if (ox * oy > most) most = ox * oy, best = all[i];
  }
  return best;
}
}  // namespace

bool is_fullscreen(GLFWwindow *w) { return glfwGetWindowMonitor(w) != nullptr; }

void set_fullscreen(GLFWwindow *w, bool on) {
  if (on == is_fullscreen(w)) return;
  if (on) {
    GLFWmonitor *m = monitor_of(w);
    const GLFWvidmode *mode = m ? glfwGetVideoMode(m) : nullptr;
    if (!mode) return;
    glfwGetWindowPos(w, &g_x, &g_y);
    glfwGetWindowSize(w, &g_w, &g_h);
    // stay up when another window is clicked: the picture may be on a TV while the laptop is used
    glfwSetWindowAttrib(w, GLFW_AUTO_ICONIFY, GLFW_FALSE);
    glfwSetWindowMonitor(w, m, 0, 0, mode->width, mode->height, mode->refreshRate);
    KP_LOGI("window: full screen, %d x %d at %d Hz", mode->width, mode->height, mode->refreshRate);
  } else {
    glfwSetWindowMonitor(w, nullptr, g_x, g_y, g_w, g_h, 0);
  }
  glfwSwapInterval(1);  // (some drivers forget it across the change)
}

void beep() {
#if defined(_WIN32)
  MessageBeep(MB_ICONWARNING);
#endif
}
#endif

void keep_awake(bool on) {
  static bool was = false;
  if (on == was) return;
  was = on;
#if defined(__APPLE__)
  static IOPMAssertionID id = 0;
  if (on) {
    if (IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleDisplaySleep, kIOPMAssertionLevelOn,
                                    CFSTR("fpvDESK is showing live video"), &id) != kIOReturnSuccess)
      id = 0;
  } else if (id) {
    IOPMAssertionRelease(id);
    id = 0;
  }
#elif defined(_WIN32)
  SetThreadExecutionState(on ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : ES_CONTINUOUS);
#endif
  KP_LOGI("screen: %s", on ? "kept awake while there is a picture" : "may sleep again");
}

}  // namespace fpvdesk
