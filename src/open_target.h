// fpvDESK: which adapter this window's radio opens (fpvDROID's radio opens "the first one on the bus"; the build's
// copy of radio.cpp asks here instead, CMakeLists.txt). Several adapters: one fpvDESK window each.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <mutex>
#include <string>

namespace fpvdesk {

struct OpenTarget {
  std::mutex m;
  int bus = -1;      // -1: any
  std::string port;  // "": any
};
inline OpenTarget &open_target() {
  static OpenTarget t;
  return t;
}
inline void set_open_target(int bus, const std::string &port) {
  std::lock_guard<std::mutex> l(open_target().m);
  open_target().bus = bus;
  open_target().port = port;
}
inline int open_target_bus() {
  std::lock_guard<std::mutex> l(open_target().m);
  return open_target().bus;
}
inline std::string open_target_port() {
  std::lock_guard<std::mutex> l(open_target().m);
  return open_target().port;
}

}  // namespace fpvdesk
