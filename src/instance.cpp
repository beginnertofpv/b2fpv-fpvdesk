// fpvDESK: see instance.h.
// SPDX-License-Identifier: GPL-2.0-only
#include "instance.h"

#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <spawn.h>
#include <sys/file.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
extern char **environ;
#endif

namespace fpvdesk {

namespace {
int g_number = 1;

// Holds lock file n until the process ends (the system lets go of it then, even on a crash). True if taken.
bool take(const std::string &dir, int n) {
  const std::string path = dir + "/window-" + std::to_string(n) + ".lock";
#if defined(_WIN32)
  const int len = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
  std::wstring w(len, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, w.data(), len);
  HANDLE h = CreateFileW(w.c_str(), GENERIC_READ | GENERIC_WRITE, 0 /* nobody else */, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  return h != INVALID_HANDLE_VALUE;  // kept open (leaked) on purpose
#else
  const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
  if (fd < 0) return n == 1;  // can't lock at all: behave as the only window
  if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
    ::close(fd);
    return false;
  }
  return true;  // fd kept open (leaked) on purpose
#endif
}

std::string self_exe() {
#if defined(_WIN32)
  wchar_t b[MAX_PATH];
  const DWORD n = GetModuleFileNameW(nullptr, b, MAX_PATH);
  const int len = WideCharToMultiByte(CP_UTF8, 0, b, int(n), nullptr, 0, nullptr, nullptr);
  std::string s(len, '\0');
  WideCharToMultiByte(CP_UTF8, 0, b, int(n), s.data(), len, nullptr, nullptr);
  return s;
#elif defined(__APPLE__)
  char b[4096];
  uint32_t n = sizeof b;
  return _NSGetExecutablePath(b, &n) == 0 ? std::string(b) : std::string();
#else
  char b[4096];
  const ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
  return n > 0 ? std::string(b, size_t(n)) : std::string();
#endif
}
}  // namespace

int claim_window_number(const std::string &dir) {
  for (int n = 1; n <= kMaxWindows; n++)
    if (take(dir, n)) return g_number = n;
  return g_number = kMaxWindows;  // all taken: share the last (it won't find a free adapter anyway)
}

int window_number() { return g_number; }
std::string window_suffix() { return g_number == 1 ? "" : " " + std::to_string(g_number); }

bool open_another_window() {
  const std::string exe = self_exe();
  if (exe.empty()) return false;
#if defined(_WIN32)
  const int len = MultiByteToWideChar(CP_UTF8, 0, exe.c_str(), -1, nullptr, 0);
  std::wstring w(len, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, exe.c_str(), -1, w.data(), len);
  std::wstring cmd = L"\"" + std::wstring(w.c_str()) + L"\"";
  STARTUPINFOW si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(w.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
#else
#if defined(__APPLE__)
  // a new copy of the .app (open -n), so the Mac treats it as its own window with a Dock icon
  const auto at = exe.find(".app/Contents/MacOS/");
  if (at != std::string::npos) {
    const std::string app = exe.substr(0, at + 4);
    const char *argv[] = {"/usr/bin/open", "-n", app.c_str(), nullptr};
    pid_t pid;
    return posix_spawn(&pid, "/usr/bin/open", nullptr, nullptr, const_cast<char **>(argv), environ) == 0;
  }
#endif
  const char *argv[] = {exe.c_str(), nullptr};
  pid_t pid;
  return posix_spawn(&pid, exe.c_str(), nullptr, nullptr, const_cast<char **>(argv), environ) == 0;
#endif
}

}  // namespace fpvdesk
