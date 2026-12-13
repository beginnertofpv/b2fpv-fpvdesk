# libusb for macOS, built from fpvDROID's pinned copy (third_party/libusb) without Homebrew or its configure script
# (the same way fpvDROID's web build makes its own). Installs libusb-1.0.a, libusb.h and libusb-1.0.pc, so devourer's
# pkg-config finds it. The app links the frameworks libusb needs (IOKit, CoreFoundation, Security) itself.
# SPDX-License-Identifier: GPL-2.0-only
cmake_minimum_required(VERSION 3.21)
project(libusb_mac C)
set(LIBUSB_SRC "" CACHE PATH "libusb source tree")
set(S ${LIBUSB_SRC}/libusb)
add_library(usb-1.0 STATIC ${S}/core.c ${S}/descriptor.c ${S}/hotplug.c ${S}/io.c ${S}/strerror.c ${S}/sync.c
            ${S}/os/events_posix.c ${S}/os/threads_posix.c ${S}/os/darwin_usb.c)
# config.h: libusb's own, written for its Xcode project
target_include_directories(usb-1.0 PRIVATE ${LIBUSB_SRC}/Xcode ${S} ${S}/os)
target_compile_options(usb-1.0 PRIVATE -O2 -fvisibility=hidden -Wno-deprecated-declarations)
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
