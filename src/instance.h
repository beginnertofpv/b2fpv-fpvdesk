// fpvDESK: several adapters, one fpvDESK window (process) each. Each window takes the lowest free number 1..8 for as
// long as it runs (a lock file in the settings folder), and keeps its own settings, log and OBS port by it; each
// takes an adapter no other window is using.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string>

namespace fpvdesk {

constexpr int kMaxWindows = 8;

// The number this window took (1: the first, with the settings and log it always had). Call once, early.
int claim_window_number(const std::string &settings_dir);
int window_number();
// "", or " 2", " 3"... for names: settings-2.json, fpvdesk-2.log, the title "fpvDESK 2"
std::string window_suffix();

// Start another fpvDESK window (it takes the next free number and adapter). False if it couldn't be started.
bool open_another_window();

}  // namespace fpvdesk
