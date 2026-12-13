// fpvDESK: the radio's thread placement (fpvDROID native/radio/thread_placement.h) for macOS.
// The Linux version reads /sys and uses sched_setaffinity, which macOS does not have. On a Mac the scheduler is told
// what a thread is for instead (its QoS class): USER_INTERACTIVE keeps the USB stream, DSP and decode threads on the
// performance cores of an Apple Silicon chip, which is what the Linux version's core picking is for.
// SPDX-License-Identifier: GPL-2.0-only
#include "thread_placement.h"

#ifdef __APPLE__
#include <pthread.h>
#include <pthread/qos.h>

#include "log.h"

namespace kp {

void boost_thread(const char *what) {
  const int rc = pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
  KP_LOGI("radio: %s thread QoS user-interactive: %s", what, rc == 0 ? "ok" : "refused");
}

void keep_off_slow_cores(const char *what, bool on) {
  if (on) pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
  KP_LOGI("radio: %s thread on performance cores (QoS): %s", what, on ? "on" : "left to the OS");
}

int fastest_core(bool *alone) {
  if (alone) *alone = false;
  return -1;  // macOS does not let a thread be pinned to a core
}

bool keep_on_core(int) { return false; }
void any_core() {}

}  // namespace kp
#endif  // (elsewhere CMake builds fpvDROID's own thread_placement.cpp instead)
