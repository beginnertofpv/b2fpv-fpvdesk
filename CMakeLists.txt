# fpvDESK: fpvDROID's receiver (analog, and HDZero as a beta, over an RTL8812BU Wi-Fi adapter) as a desktop app.
# The radio and the decoders are fpvDROID's own sources (FPVDROID_DIR, fetched by build-mac.sh at a pinned commit);
# this project adds the window (GLFW + Dear ImGui over OpenGL 3.2), the adapter's USB 3 switch, and a macOS version
# of the one Linux-only radio file. The firmware the adapter runs (MIPS) is prebuilt in fw/, so no MIPS toolchain is
# needed.
# SPDX-License-Identifier: GPL-2.0-only
cmake_minimum_required(VERSION 3.22)
project(fpvdesk C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET 12.0)
endif()

set(FPVDROID_DIR ${CMAKE_CURRENT_SOURCE_DIR}/fpvDROID CACHE PATH "fpvDROID source tree")
option(FPVDESK_SIM "Also build fpvdesk_sim: the app over a recording instead of an adapter (KP_SIM_FILE)" OFF)
set(N ${FPVDROID_DIR}/native)
set(WSDR ${FPVDROID_DIR}/third_party/wifi-sdr)

# ---- fpvDROID's patches to wifi-sdr and devourer (git apply, once) ----
set(FPVDROID_ROOT ${FPVDROID_DIR})
include(${N}/cmake/patches.cmake)

# ---- devourer (the chip's bring-up): only the dies an RTL8812BU/CU/EU has ----
foreach(opt JAGUAR1 8814 JAGUAR2_8821C 8733B KESTREL_8852B KESTREL_8852C PCIE MT7612U)
  set(DEVOURER_${opt} OFF CACHE BOOL "" FORCE)
endforeach()
foreach(opt JAGUAR2_8822B JAGUAR3_8822C JAGUAR3_8822E)
  set(DEVOURER_${opt} ON CACHE BOOL "" FORCE)
endforeach()
# libusb's folder for every target (devourer links it by name)
find_package(PkgConfig REQUIRED)
pkg_check_modules(KP_LIBUSB REQUIRED libusb-1.0)
link_directories(${KP_LIBUSB_LIBRARY_DIRS})
add_subdirectory(${WSDR}/external/devourer devourer EXCLUDE_FROM_ALL)

# ---- wifi-sdr's receive core, with the prebuilt on-chip programs (fw/) ----
add_library(wsdrcore STATIC ${WSDR}/src/rtlreg.cpp ${WSDR}/src/session.cpp ${WSDR}/src/la88xx.cpp
            ${WSDR}/src/cpu88xx.cpp ${WSDR}/src/c2h88xx.cpp ${WSDR}/src/stream88xx.cpp ${WSDR}/src/cpu8822c.cpp
            ${WSDR}/src/stream_cu.cpp ${WSDR}/src/receiver.cpp ${WSDR}/src/usbmode.cpp)
target_include_directories(wsdrcore PUBLIC ${WSDR}/src ${WSDR}/external/devourer/examples/common
                           ${CMAKE_CURRENT_SOURCE_DIR}/fw)
target_link_libraries(wsdrcore PUBLIC devourer)

# ---- fpvDROID's DSP, HDZero decoder and radio ----
add_library(fpvdroid_dsp STATIC ${N}/dsp/video.cpp ${N}/dsp/acquire.cpp ${N}/dsp/burst_lock.cpp
            ${N}/dsp/carrier_span.cpp ${N}/dsp/colour_cells.cpp ${N}/dsp/ntsc_reference.cpp ${N}/dsp/pal_reference.cpp
            ${N}/dsp/channel_filter.cpp ${N}/dsp/dc_restore.cpp ${N}/dsp/deinterlace.cpp ${N}/dsp/demod.cpp
            ${N}/dsp/drawn_levels.cpp ${N}/dsp/field_rhythm.cpp ${N}/dsp/filter_colour.cpp ${N}/dsp/fold.cpp
            ${N}/dsp/frame_comb.cpp ${N}/dsp/half_demod.cpp ${N}/dsp/line_clock.cpp ${N}/dsp/line_draw.cpp
            ${N}/dsp/line_hold.cpp ${N}/dsp/line_separator.cpp ${N}/dsp/noise_filter.cpp ${N}/dsp/picture_filters.cpp
            ${N}/dsp/picture_levels.cpp ${N}/dsp/spectrum.cpp ${N}/dsp/step_grid.cpp ${N}/dsp/digital.cpp
            ${N}/dsp/wifi.cpp ${N}/dsp/sync_levels.cpp ${N}/dsp/torn_lines.cpp ${N}/dsp/vert_sync.cpp ${N}/dsp/log.cpp)
target_include_directories(fpvdroid_dsp PUBLIC ${N}/dsp)
target_compile_options(fpvdroid_dsp PRIVATE -O3 -ffast-math)

add_library(hdz_dsp STATIC ${N}/dsp/hdz/tables.cpp ${N}/dsp/hdz/blocks.cpp ${N}/dsp/hdz/resample.cpp
            ${N}/dsp/hdz/fft.cpp ${N}/dsp/hdz/frontend.cpp ${N}/dsp/hdz/channel.cpp ${N}/dsp/hdz/datalink.cpp
            ${N}/dsp/hdz/hdz.cpp ${N}/dsp/hdz/select.cpp ${N}/dsp/hdz/prefix.cpp ${N}/dsp/hdz/doubt.cpp
            ${N}/dsp/hdz/frames.cpp ${N}/dsp/hdz/skip_count.cpp)
target_include_directories(hdz_dsp PUBLIC ${N}/dsp/hdz)
target_link_libraries(hdz_dsp PUBLIC fpvdroid_dsp)
target_compile_options(hdz_dsp PRIVATE -O3 -ffast-math)

# thread_placement.cpp is fpvDROID's, Linux-first: a copy with its two Linux-only calls (a thread's nice level)
# routed to src/fpvdesk_port.h, which does the same on macOS (QoS classes) and Windows (thread priorities)
file(READ ${N}/radio/thread_placement.cpp KP_TP)
string(REPLACE "#include <sys/resource.h>" "" KP_TP "${KP_TP}")
string(REPLACE "#include \"log.h\"" "#include \"log.h\"\n#include \"fpvdesk_port.h\"" KP_TP "${KP_TP}")
string(REPLACE "const int tid = static_cast<int>(gettid());\n  const int rc = setpriority(PRIO_PROCESS, tid, -10);"
               "const int tid = 0;\n  const int rc = fpvdesk_thread_priority(true);" KP_TP "${KP_TP}")
string(REPLACE "const int tid = static_cast<int>(gettid());\n  const int rc = setpriority(PRIO_PROCESS, tid, 10);"
               "const int tid = 0;\n  const int rc = fpvdesk_thread_priority(false);" KP_TP "${KP_TP}")
if(KP_TP MATCHES "gettid|setpriority")
  message(FATAL_ERROR "fpvDROID's thread_placement.cpp changed: update the replacements in CMakeLists.txt")
endif()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/thread_placement_port.cpp "${KP_TP}")
set(KP_PLACEMENT ${CMAKE_CURRENT_BINARY_DIR}/thread_placement_port.cpp)
set_source_files_properties(${KP_PLACEMENT} PROPERTIES INCLUDE_DIRECTORIES "${N}/radio;${CMAKE_CURRENT_SOURCE_DIR}/src")
# radio.cpp is fpvDROID's: a copy that opens the adapter this window was given (several adapters, one window each:
# src/open_target.h) instead of the first one on the bus
file(READ ${N}/radio/radio.cpp KP_RADIO_CPP)
string(REPLACE "rx->open(wsdr::kPid8812bu, s, -1, {}, fd);"
               "rx->open(wsdr::kPid8812bu, s, fpvdesk::open_target_bus(), fpvdesk::open_target_port(), fd);"
               KP_RADIO_CPP "${KP_RADIO_CPP}")
if(NOT KP_RADIO_CPP MATCHES "open_target_bus")
  message(FATAL_ERROR "fpvDROID's radio.cpp changed: update the open() replacement in CMakeLists.txt")
endif()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/radio_port.cpp "#include \"open_target.h\"\n${KP_RADIO_CPP}")
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/radio_port.cpp PROPERTIES
                            INCLUDE_DIRECTORIES "${N}/radio;${CMAKE_CURRENT_SOURCE_DIR}/src")
set(KP_RADIO_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/radio_port.cpp ${N}/radio/radio_hdz.cpp ${N}/radio/radio_status.cpp
    ${N}/radio/radio_watch.cpp ${N}/radio/analog_gain.cpp ${N}/radio/blind_spot_repair.cpp ${N}/radio/antenna_weights.cpp ${N}/radio/combine.cpp ${N}/radio/fallback_policy.cpp ${N}/radio/frame_gate.cpp
    ${N}/radio/gain_control.cpp ${N}/radio/hdz_scan.cpp ${N}/radio/hdz_watch.cpp ${N}/radio/osd_draw.cpp
    ${N}/radio/pilots.cpp ${N}/radio/recording.cpp ${N}/radio/scan.cpp ${N}/radio/steps.cpp ${N}/radio/sweep.cpp
    ${KP_PLACEMENT})
find_package(Threads REQUIRED)

# ---- the window: GLFW + Dear ImGui ----
find_package(OpenGL REQUIRED)
find_package(PkgConfig REQUIRED)
# GLFW: from source when FPVDESK_GLFW_SRC names a checkout (build-mac.sh), else the system's (pkg-config)
set(FPVDESK_GLFW_SRC "" CACHE PATH "GLFW source tree to build with the app")
if(FPVDESK_GLFW_SRC)
  foreach(opt GLFW_BUILD_DOCS GLFW_BUILD_TESTS GLFW_BUILD_EXAMPLES GLFW_INSTALL)
    set(${opt} OFF CACHE BOOL "" FORCE)
  endforeach()
  add_subdirectory(${FPVDESK_GLFW_SRC} glfw EXCLUDE_FROM_ALL)
  set(KP_GLFW glfw)
else()
  pkg_check_modules(GLFW REQUIRED IMPORTED_TARGET glfw3)
  set(KP_GLFW PkgConfig::GLFW)
endif()
set(IMGUI ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
add_library(imgui STATIC ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp
            ${IMGUI}/imgui_widgets.cpp ${IMGUI}/imgui_impl_glfw.cpp ${IMGUI}/imgui_impl_opengl3.cpp)
if(WIN32)
  target_sources(imgui PRIVATE ${IMGUI}/imgui_impl_dx11.cpp)  # (src/gfx.h)
  set_source_files_properties(${IMGUI}/imgui_impl_dx11.cpp PROPERTIES COMPILE_DEFINITIONS "D3DCompile=fpvdesk_d3dcompile")
endif()
target_include_directories(imgui PUBLIC ${IMGUI})
target_link_libraries(imgui PUBLIC ${KP_GLFW} OpenGL::GL)

# the fonts (B2FPV's Bebas Neue and Barlow Condensed) and the HDZero OSD font, built into the program
set(EMBEDDED ${CMAKE_CURRENT_BINARY_DIR}/embedded.cpp)
set(EMBED_FILES "bebas=${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/BebasNeue-Regular.ttf"
    "barlow=${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/BarlowCondensed-Medium.ttf"
    "barlow_semibold=${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/BarlowCondensed-SemiBold.ttf"
    "osd_font=${CMAKE_CURRENT_SOURCE_DIR}/assets/BTFL_000.bmp")
set(EMBED_DEPS)
foreach(f ${EMBED_FILES})
  string(REGEX REPLACE "^[^=]*=" "" path "${f}")
  list(APPEND EMBED_DEPS ${path})
endforeach()
string(REPLACE ";" "|" EMBED_ARG "${EMBED_FILES}")
add_custom_command(OUTPUT ${EMBEDDED}
  COMMAND ${CMAKE_COMMAND} -DOUT=${EMBEDDED} "-DFILES=${EMBED_ARG}" -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS ${EMBED_DEPS} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake VERBATIM)
add_library(fpvdesk_embedded STATIC ${EMBEDDED})

set(FPVDESK_VERSION 0.6.3)
set(APP_SOURCES src/main.cpp src/adapter.cpp src/bmp.cpp src/settings.cpp src/picture_filters.cpp src/usb_check.cpp
    src/feed_server.cpp src/recorder.cpp src/instance.cpp src/window_mode.cpp
    src/spectrum_log.cpp src/gfx.cpp)
# (the .mm files build as C++ sources: clang knows them by name. Enabling OBJCXX would take GLFW's .m files too)
# the H.264 writer: AVFoundation (Mac), Media Foundation (Windows), none elsewhere
if(APPLE)
  list(APPEND APP_SOURCES src/h264_file_mac.mm src/window_mode_mac.mm)
  set_source_files_properties(src/h264_file_mac.mm src/window_mode_mac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
elseif(WIN32)
  list(APPEND APP_SOURCES src/h264_file_win.cpp)
else()
  list(APPEND APP_SOURCES src/h264_file_stub.cpp)
endif()
# (the picture's clean-ups work on every pixel: -O3 lets the compiler do many at a time)
set_source_files_properties(src/picture_filters.cpp PROPERTIES COMPILE_OPTIONS "-O3")
function(fpvdesk_app target)
  target_include_directories(${target} PRIVATE src third_party/json third_party/stb ${N}/radio)
  target_link_libraries(${target} PRIVATE hdz_dsp fpvdroid_dsp wsdrcore imgui fpvdesk_embedded Threads::Threads)
  target_compile_options(${target} PRIVATE -O2 -Wall)
  target_compile_definitions(${target} PRIVATE FPVDESK_VERSION="${FPVDESK_VERSION}")
  fpvdesk_system_libs(${target})
endfunction()
# what libusb and the window need from the system
function(fpvdesk_system_libs target)
  if(APPLE)
    target_link_libraries(${target} PRIVATE "-framework Cocoa" "-framework IOKit" "-framework CoreFoundation"
                          "-framework Security" "-framework AVFoundation" "-framework CoreMedia"
                          "-framework CoreVideo" objc)
  elseif(WIN32)
    # one .exe: the C++ runtime and winpthreads linked in, no DLLs beside it
    target_link_libraries(${target} PRIVATE -static setupapi ole32 winmm ws2_32 mfuuid shell32 uuid)
  endif()
endfunction()

if(APPLE)
  set(MACOSX_BUNDLE_BUNDLE_NAME fpvDESK)
  set(MACOSX_BUNDLE_GUI_IDENTIFIER com.b2fpv.fpvdesk)
  set(MACOSX_BUNDLE_SHORT_VERSION_STRING ${FPVDESK_VERSION})
  set(MACOSX_BUNDLE_ICON_FILE fpvdesk.icns)
  set(ICON ${CMAKE_CURRENT_SOURCE_DIR}/mac/fpvdesk.icns)
  set_source_files_properties(${ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  add_executable(fpvdesk MACOSX_BUNDLE ${APP_SOURCES} ${KP_RADIO_SOURCES} ${ICON})
  set_target_properties(fpvdesk PROPERTIES OUTPUT_NAME fpvDESK
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/mac/Info.plist.in)
elseif(WIN32)
  # the icon and the version Windows shows in the file's Properties
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/win/fpvdesk.rc.in ${CMAKE_CURRENT_BINARY_DIR}/fpvdesk.rc @ONLY)
  add_executable(fpvdesk WIN32 ${APP_SOURCES} ${KP_RADIO_SOURCES} ${CMAKE_CURRENT_BINARY_DIR}/fpvdesk.rc)
  set_target_properties(fpvdesk PROPERTIES OUTPUT_NAME fpvDESK)
else()
  add_executable(fpvdesk ${APP_SOURCES} ${KP_RADIO_SOURCES})
endif()
fpvdesk_app(fpvdesk)

# fpvDROID's command-line receiver (kp_live), for testing an adapter on this computer: --test, --scan, --watch
add_executable(fpvdesk_live ${N}/tools/kp_live.cpp ${KP_RADIO_SOURCES})
target_include_directories(fpvdesk_live PRIVATE ${N}/radio)
target_link_libraries(fpvdesk_live PRIVATE hdz_dsp fpvdroid_dsp wsdrcore Threads::Threads)
fpvdesk_system_libs(fpvdesk_live)
if(WIN32)
  target_compile_definitions(fpvdesk_live PRIVATE SIGPIPE=13)  # Windows has no SIGPIPE; kp_live only ignores it
endif()

if(FPVDESK_SIM)
  # the same app with fpvDROID's simulated receiver: a recording (kp_gen) plays as a tunable adapter
  add_executable(fpvdesk_sim ${APP_SOURCES} ${KP_RADIO_SOURCES} ${N}/tools/sim_receiver.cpp)
  target_link_libraries(fpvdesk_sim PRIVATE devourer)
  target_compile_definitions(fpvdesk_sim PRIVATE FPVDESK_SIMULATED=1)
  fpvdesk_app(fpvdesk_sim)
endif()
