// fpvDESK: full screen, and the few other things that are each system's own: a beep, keeping the screen awake.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
struct GLFWwindow;

namespace fpvdesk {

// Full screen on the display the window is on. Mac: the system's own (the green button does the same, and the window
// gets a Space of its own); Windows / Linux: a borderless window over that whole display.
bool is_fullscreen(GLFWwindow *w);
void set_fullscreen(GLFWwindow *w, bool on);

void beep();

// While on, the display and the computer do not go to sleep. Call it from the window's thread, as often as liked.
void keep_awake(bool on);

}  // namespace fpvdesk
