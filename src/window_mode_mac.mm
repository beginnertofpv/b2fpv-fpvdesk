// fpvDESK: see window_mode.h.
// SPDX-License-Identifier: GPL-2.0-only
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#import <Cocoa/Cocoa.h>

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include "window_mode.h"

namespace fpvdesk {

bool is_fullscreen(GLFWwindow *w) {
  NSWindow *win = glfwGetCocoaWindow(w);
  return (win.styleMask & NSWindowStyleMaskFullScreen) != 0;
}

void set_fullscreen(GLFWwindow *w, bool on) {
  if (on == is_fullscreen(w)) return;
  NSWindow *win = glfwGetCocoaWindow(w);
  win.collectionBehavior |= NSWindowCollectionBehaviorFullScreenPrimary;
  [win toggleFullScreen:nil];
}

void beep() { NSBeep(); }

}  // namespace fpvdesk
