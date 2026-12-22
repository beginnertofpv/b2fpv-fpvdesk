// SPDX-License-Identifier: GPL-2.0-only
#include "adapter.h"

#include <libusb.h>

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include <future>
#include <memory>
#ifndef _WIN32
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
extern char **environ;
#endif

#include "session.h"
#include "usbmode.h"

namespace fpvdesk {

std::string Adapter::name() const {
  const char *chip = rtl_pid == wsdr::kPid8812bu   ? "RTL8812BU"
                     : rtl_pid == wsdr::kPid8812cu ? "RTL8812CU"
                     : rtl_pid == wsdr::kPid8812eu ? "RTL8812EU"
                                                   : "Realtek";
  char s[64];
  std::snprintf(s, sizeof s, "%s (%04x:%04x)", chip, vid, pid);
  return s;
}

static std::string port_path(libusb_device *d) {
  uint8_t p[8];
  const int n = libusb_get_port_numbers(d, p, sizeof p);
  std::string s;
  for (int i = 0; i < n; i++) s += (i ? "." : "") + std::to_string(p[i]);
  return s;
}

std::vector<Adapter> find_adapters() {
  std::vector<Adapter> out;
  libusb_context *ctx = nullptr;
  if (libusb_init(&ctx) != 0) return out;
  libusb_device **list = nullptr;
  const ssize_t n = libusb_get_device_list(ctx, &list);
  for (ssize_t i = 0; i < n; i++) {
    libusb_device_descriptor dd{};
    if (libusb_get_device_descriptor(list[i], &dd) != 0) continue;
    const uint16_t rtl = wsdr::realtek_pid(dd.idVendor, dd.idProduct);
    if (rtl != wsdr::kPid8812bu && rtl != wsdr::kPid8812cu && rtl != wsdr::kPid8812eu) continue;
    Adapter a;
    a.present = true;
    a.vid = dd.idVendor;
    a.pid = dd.idProduct;
    a.rtl_pid = rtl;
    a.bus = libusb_get_bus_number(list[i]);
    a.port = port_path(list[i]);
    a.usb3 = libusb_get_device_speed(list[i]) >= LIBUSB_SPEED_SUPER;
    out.push_back(a);
  }
  if (list) libusb_free_device_list(list, 1);
  libusb_exit(ctx);
  // the same order every time (the bus's list isn't): by bus, then port
  std::sort(out.begin(), out.end(), [](const Adapter &x, const Adapter &y) {
    return x.bus != y.bus ? x.bus < y.bus : x.port < y.port;
  });
  return out;
}

Adapter find_adapter() {
  const auto all = find_adapters();
  return all.empty() ? Adapter{} : all.front();
}

// The switch ends with the adapter dropping off the bus on purpose. On macOS libusb can then wait for ever while it
// lets go of the vanished device, so the switch runs in a helper process (this app, started again with
// --usb3-switch) that is killed if it has not finished in a few seconds: by then the adapter has switched anyway.
#ifndef _WIN32
static std::string self_path() {
#ifdef __APPLE__
  char buf[4096];
  uint32_t n = sizeof buf;
  if (_NSGetExecutablePath(buf, &n) == 0) return buf;
  return "";
#else
  char buf[4096];
  const ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
  return n > 0 ? std::string(buf, size_t(n)) : "";
#endif
}

int usb3_switch_helper(int argc, char **argv) {
  // fpvDESK --usb3-switch RTL_PID BUS PORT FORCE
  if (argc < 6) return 2;
  std::string detail;
  const auto r = wsdr::request_usb3(uint16_t(std::strtoul(argv[2], nullptr, 16)), std::atoi(argv[3]), argv[4],
                                    &detail, std::atoi(argv[5]) != 0);
  std::printf("%s%s%s\n", wsdr::usb3_switch_name(r), detail.empty() ? "" : ": ", detail.c_str());
  std::fflush(stdout);
  _exit(r == wsdr::Usb3Switch::Requested ? 10 : 0);  // no clean-up: that is what can hang
}

#endif

#ifdef _WIN32
// Windows: WinUSB lets go of a vanished adapter, so the switch runs here, on a thread that is waited for 8 s at
// most (and left behind if it never comes back: the adapter has switched by then anyway)
int usb3_switch_helper(int, char **) { return 2; }

std::string switch_to_usb3(const Adapter &a, bool force, bool *requested) {
  if (requested) *requested = false;
  auto done = std::make_shared<std::promise<std::pair<wsdr::Usb3Switch, std::string>>>();
  auto got = done->get_future();
  std::thread([a, force, done] {
    std::string detail;
    const auto r = wsdr::request_usb3(a.rtl_pid, a.bus, a.port, &detail, force);
    done->set_value({r, detail});
  }).detach();
  if (got.wait_for(std::chrono::seconds(8)) != std::future_status::ready) {
    if (requested) *requested = true;
    return "requested (the adapter did not answer after dropping off)";
  }
  const auto [r, detail] = got.get();
  if (requested) *requested = r == wsdr::Usb3Switch::Requested;
  std::string out = wsdr::usb3_switch_name(r);
  if (!detail.empty()) out += ": " + detail;
  return out;
}
#else
std::string switch_to_usb3(const Adapter &a, bool force, bool *requested) {
  if (requested) *requested = false;
  const std::string exe = self_path();
  if (exe.empty()) return "cannot find the app's own path";
  char pid[8], bus[8];
  std::snprintf(pid, sizeof pid, "%04x", a.rtl_pid);
  std::snprintf(bus, sizeof bus, "%d", a.bus);
  std::vector<std::string> args = {exe, "--usb3-switch", pid, bus, a.port, force ? "1" : "0"};
  std::vector<char *> av;
  for (auto &s : args) av.push_back(s.data());
  av.push_back(nullptr);
  pid_t child = 0;
  if (posix_spawn(&child, exe.c_str(), nullptr, nullptr, av.data(), environ) != 0) return "could not start the helper";
  int st = 0;
  for (int i = 0; i < 80; i++) {  // 8 s
    if (waitpid(child, &st, WNOHANG) == child) {
      const bool req = WIFEXITED(st) && WEXITSTATUS(st) == 10;
      if (requested) *requested = req;
      return req ? "requested" : "not switched (exit " + std::to_string(WIFEXITED(st) ? WEXITSTATUS(st) : -1) + ")";
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  kill(child, SIGKILL);
  waitpid(child, &st, 0);
  if (requested) *requested = true;  // it hung letting go of the adapter: the switch was written
  return "requested (helper stopped after the adapter dropped off)";
}
#endif

}  // namespace fpvdesk
