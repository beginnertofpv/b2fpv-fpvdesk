// fpvDESK: what fpvDROID's thread_placement.cpp needs from Linux, for macOS and Windows. The build makes a copy of
// that file with its two Linux-only calls (gettid + setpriority, a thread's "nice") routed here (CMakeLists.txt).
// up: the radio's busy threads (boost_thread); down: its background ones (calm_thread). Returns 0 when taken.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#if defined(__APPLE__)
#include <pthread.h>
#include <pthread/qos.h>
// On a Mac a thread says what it is for: USER_INTERACTIVE keeps it on the performance cores of an Apple chip
inline int fpvdesk_thread_priority(bool up) {
  return pthread_set_qos_class_self_np(up ? QOS_CLASS_USER_INTERACTIVE : QOS_CLASS_UTILITY, 0);
}
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
inline int fpvdesk_thread_priority(bool up) {
  return SetThreadPriority(GetCurrentThread(), up ? THREAD_PRIORITY_HIGHEST : THREAD_PRIORITY_BELOW_NORMAL) ? 0 : -1;
}
#else
#include <sys/resource.h>
#include <unistd.h>
inline int fpvdesk_thread_priority(bool up) {
  return setpriority(PRIO_PROCESS, static_cast<int>(gettid()), up ? -10 : 10);
}
#endif
