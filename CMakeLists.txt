# fpvDESK: fpvDROID's receiver (analog + HDZero over an RTL8812BU Wi-Fi adapter) as a desktop app for macOS.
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
            ${N}/dsp/channel_filter.cpp ${N}/dsp/dc_restore.cpp ${N}/dsp/deinterlace.cpp ${N}/dsp/demod.cpp
            ${N}/dsp/field_rhythm.cpp ${N}/dsp/filter_colour.cpp ${N}/dsp/fold.cpp ${N}/dsp/line_draw.cpp
            ${N}/dsp/line_hold.cpp ${N}/dsp/line_separator.cpp ${N}/dsp/picture_filters.cpp ${N}/dsp/spectrum.cpp
            ${N}/dsp/step_grid.cpp ${N}/dsp/digital.cpp ${N}/dsp/wifi.cpp ${N}/dsp/sync_levels.cpp
            ${N}/dsp/vert_sync.cpp ${N}/dsp/log.cpp)
target_include_directories(fpvdroid_dsp PUBLIC ${N}/dsp)
target_compile_options(fpvdroid_dsp PRIVATE -O3 -ffast-math)
add_library(hdz_dsp STATIC ${N}/dsp/hdz/tables.cpp ${N}/dsp/hdz/blocks.cpp ${N}/dsp/hdz/resample.cpp
            ${N}/dsp/hdz/fft.cpp ${N}/dsp/hdz/frontend.cpp ${N}/dsp/hdz/channel.cpp ${N}/dsp/hdz/datalink.cpp
            ${N}/dsp/hdz/hdz.cpp ${N}/dsp/hdz/select.cpp)
target_include_directories(hdz_dsp PUBLIC ${N}/dsp/hdz)
target_compile_options(hdz_dsp PRIVATE -O3 -ffast-math)

if(APPLE)
  set(KP_PLACEMENT ${CMAKE_CURRENT_SOURCE_DIR}/src/thread_placement_mac.cpp)
else()
  set(KP_PLACEMENT ${N}/radio/thread_placement.cpp)
endif()
set(KP_RADIO_SOURCES ${N}/radio/radio.cpp ${N}/radio/radio_hdz.cpp ${N}/radio/radio_status.cpp
    ${N}/radio/blind_spot_repair.cpp ${N}/radio/combine.cpp ${N}/radio/fallback_policy.cpp ${N}/radio/frame_gate.cpp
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
target_include_directories(imgui PUBLIC ${IMGUI})
target_link_libraries(imgui PUBLIC ${KP_GLFW} OpenGL::GL)

set(APP_SOURCES src/main.cpp src/adapter.cpp src/bmp.cpp src/settings.cpp)
function(fpvdesk_app target)
  target_include_directories(${target} PRIVATE src third_party/json ${N}/radio)
  target_link_libraries(${target} PRIVATE fpvdroid_dsp hdz_dsp wsdrcore imgui Threads::Threads)
  target_compile_options(${target} PRIVATE -O2 -Wall)
  target_compile_definitions(${target} PRIVATE
    FPVDESK_FONT="${FPVDROID_DIR}/android/app/src/main/assets/osd/BTFL_000.bmp")
  if(APPLE)
    target_link_libraries(${target} PRIVATE "-framework Cocoa" "-framework IOKit" "-framework CoreFoundation"
                          "-framework Security" objc)
  endif()
endfunction()

if(APPLE)
  set(MACOSX_BUNDLE_BUNDLE_NAME fpvDESK)
  set(MACOSX_BUNDLE_GUI_IDENTIFIER com.fpvdesk.app)
  set(MACOSX_BUNDLE_SHORT_VERSION_STRING 0.1.0)
  set(MACOSX_BUNDLE_ICON_FILE fpvdesk.icns)
  set(ICON ${CMAKE_CURRENT_SOURCE_DIR}/mac/fpvdesk.icns)
  set_source_files_properties(${ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  # the HDZero OSD font travels inside the app
  set(FONT ${FPVDROID_DIR}/android/app/src/main/assets/osd/BTFL_000.bmp)
  set_source_files_properties(${FONT} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  add_executable(fpvdesk MACOSX_BUNDLE ${APP_SOURCES} ${KP_RADIO_SOURCES} ${ICON} ${FONT})
  set_target_properties(fpvdesk PROPERTIES OUTPUT_NAME fpvDESK
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/mac/Info.plist.in)
else()
  add_executable(fpvdesk ${APP_SOURCES} ${KP_RADIO_SOURCES})
endif()
fpvdesk_app(fpvdesk)

# fpvDROID's command-line receiver (kp_live), for testing an adapter on this computer: --test, --scan, --watch
add_executable(fpvdesk_live ${N}/tools/kp_live.cpp ${KP_RADIO_SOURCES})
target_include_directories(fpvdesk_live PRIVATE ${N}/radio)
target_link_libraries(fpvdesk_live PRIVATE fpvdroid_dsp hdz_dsp wsdrcore Threads::Threads)
if(APPLE)
  target_link_libraries(fpvdesk_live PRIVATE "-framework IOKit" "-framework CoreFoundation" "-framework Security" objc)
endif()

if(FPVDESK_SIM)
  # the same app with fpvDROID's simulated receiver: a recording (kp_gen) plays as a tunable adapter
  add_executable(fpvdesk_sim ${APP_SOURCES} ${KP_RADIO_SOURCES} ${N}/tools/sim_receiver.cpp)
  target_link_libraries(fpvdesk_sim PRIVATE devourer)
  target_compile_definitions(fpvdesk_sim PRIVATE FPVDESK_SIMULATED=1)
  fpvdesk_app(fpvdesk_sim)
endif()
