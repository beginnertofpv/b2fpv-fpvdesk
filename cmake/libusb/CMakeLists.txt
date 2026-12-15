# libusb for macOS and Windows, built from fpvDROID's pinned copy (third_party/libusb) without Homebrew or its
# configure script (the way fpvDROID's web build makes its own). Installs libusb-1.0.a, libusb.h and
# libusb-1.0.pc, so devourer's pkg-config finds it. The app links what libusb needs from the system itself.
# On Windows it first applies Play RX's RAW_IO patch (patches/libusb-0001-winusb-raw-io.patch): the app then asks
# for RAW_IO on the adapter's bulk-IN endpoint (LIBUSB_WINUSB_RAW_IO=0x84), without which WinUSB cannot keep up.
# SPDX-License-Identifier: GPL-2.0-only
cmake_minimum_required(VERSION 3.21)
project(libusb_fpvdesk C)
set(LIBUSB_SRC "" CACHE PATH "libusb source tree")
set(S ${LIBUSB_SRC}/libusb)
set(common ${S}/core.c ${S}/descriptor.c ${S}/hotplug.c ${S}/io.c ${S}/strerror.c ${S}/sync.c)
if(WIN32)
  set(P ${CMAKE_CURRENT_SOURCE_DIR}/../../patches/libusb-0001-winusb-raw-io.patch)
  execute_process(COMMAND git apply --reverse --check ${P} WORKING_DIRECTORY ${LIBUSB_SRC} RESULT_VARIABLE done
                  OUTPUT_QUIET ERROR_QUIET)
  if(NOT done EQUAL 0)
    execute_process(COMMAND git apply ${P} WORKING_DIRECTORY ${LIBUSB_SRC} RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "libusb RAW_IO patch does not apply to this libusb")
    endif()
  endif()
  add_library(usb-1.0 STATIC ${common} ${S}/os/events_windows.c ${S}/os/threads_windows.c
              ${S}/os/windows_common.c ${S}/os/windows_usbdk.c ${S}/os/windows_winusb.c)
  target_include_directories(usb-1.0 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/win ${S} ${S}/os)
  target_compile_options(usb-1.0 PRIVATE -O2 -Wno-format -Wno-pointer-sign)
else()
  add_library(usb-1.0 STATIC ${common} ${S}/os/events_posix.c ${S}/os/threads_posix.c ${S}/os/darwin_usb.c)
  # config.h: libusb's own, written for its Xcode project
  target_include_directories(usb-1.0 PRIVATE ${LIBUSB_SRC}/Xcode ${S} ${S}/os)
  target_compile_options(usb-1.0 PRIVATE -O2 -fvisibility=hidden -Wno-deprecated-declarations)
endif()
install(TARGETS usb-1.0 ARCHIVE DESTINATION lib)
install(FILES ${S}/libusb.h DESTINATION include/libusb-1.0)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/libusb-1.0.pc
"prefix=${CMAKE_INSTALL_PREFIX}
Name: libusb-1.0
Description: libusb (built for fpvDESK)
Version: 1.0.29
Libs: -L\${prefix}/lib -lusb-1.0
Cflags: -I\${prefix}/include/libusb-1.0 -I\${prefix}/include
")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/libusb-1.0.pc DESTINATION lib/pkgconfig)
