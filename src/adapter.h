// fpvDESK: finding the Wi-Fi adapter on the USB bus, and switching it to USB 3 (what fpvDROID's Android side does
// with the phone's USB manager: UsbLink.kt). The radio itself then opens it (kp::Radio::open(-1)).
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace fpvdesk {

struct Adapter {
  bool present = false;
  bool usb3 = false;       // SuperSpeed now
  uint16_t vid = 0, pid = 0;
  uint16_t rtl_pid = 0;    // the Realtek chip it is (0xb812: RTL8812BU)
  int bus = 0;
  std::string port;        // "1" or "1.2"
  std::string name() const;  // "RTL8812BU (0bda:b812)"
};

// The first supported adapter on the bus (none: present false). Quick; opens nothing.
Adapter find_adapter();                // the first one
std::vector<Adapter> find_adapters();  // every one plugged in, by bus and port

// Ask the adapter to come back as a USB 3 device (it re-enumerates: look for it again in 1-3 s).
// Returns what happened, for the status line; *requested: a switch was written.
std::string switch_to_usb3(const Adapter &a, bool force, bool *requested);

// main() hands its arguments here when started as the switch's helper (argv[1] == "--usb3-switch")
int usb3_switch_helper(int argc, char **argv);

}  // namespace fpvdesk
