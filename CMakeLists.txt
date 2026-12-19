cmake_minimum_required(VERSION 3.20)
project(WGR VERSION 0.0.79 LANGUAGES C CXX)

option(WGR_PREVIEW "Build the optional SDL preview" ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(MEDIAPIPE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mediapipe" CACHE PATH "MediaPipe native SDK root")
set(MEDIAPIPE_HEADER "${MEDIAPIPE_ROOT}/include/mediapipe/tasks/c/vision/hand_landmarker/hand_landmarker.h")
set(MEDIAPIPE_LIBRARY "${MEDIAPIPE_ROOT}/mediapipe/tasks/c/libmediapipe.so")
if(NOT EXISTS "${MEDIAPIPE_HEADER}" OR NOT EXISTS "${MEDIAPIPE_LIBRARY}")
    message(FATAL_ERROR "MediaPipe SDK missing. Run bash scripts/setup_mediapipe.sh first.")
endif()

find_package(SDL3 3.2 REQUIRED CONFIG)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND REQUIRED IMPORTED_TARGET wayland-client)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
set(POINTER_XML "${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-virtual-pointer-unstable-v1.xml")
set(POINTER_HEADER "${CMAKE_CURRENT_BINARY_DIR}/wlr-virtual-pointer-client-protocol.h")
set(POINTER_CODE "${CMAKE_CURRENT_BINARY_DIR}/wlr-virtual-pointer-protocol.c")
add_custom_command(OUTPUT "${POINTER_HEADER}" "${POINTER_CODE}"
    COMMAND "${WAYLAND_SCANNER}" client-header "${POINTER_XML}" "${POINTER_HEADER}"
    COMMAND "${WAYLAND_SCANNER}" private-code "${POINTER_XML}" "${POINTER_CODE}"
    DEPENDS "${POINTER_XML}" VERBATIM)

add_library(mediapipe_native SHARED IMPORTED)
set_target_properties(mediapipe_native PROPERTIES
    IMPORTED_LOCATION "${MEDIAPIPE_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${MEDIAPIPE_ROOT}/include")

add_executable(wgr src/main.cpp src/settings.cpp src/camera.cpp src/hand_landmarker.cpp src/pose.cpp
    src/fixed_fps.cpp
    src/hyprland.cpp src/hyprland_ipc.cpp src/hyprland_reply.cpp src/virtual_pointer.cpp
    "${POINTER_HEADER}" "${POINTER_CODE}")
if(WGR_PREVIEW)
    target_sources(wgr PRIVATE src/preview.cpp)
endif()
target_compile_features(wgr PRIVATE cxx_std_23)
set_target_properties(wgr PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(wgr PRIVATE include "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(wgr PRIVATE mediapipe_native SDL3::SDL3 PkgConfig::WAYLAND)
# Only print_usage() needs the version. Keep other object files reusable across releases.
set_property(SOURCE src/settings.cpp APPEND PROPERTY COMPILE_DEFINITIONS WGR_VERSION="${PROJECT_VERSION}")
target_compile_definitions(wgr PRIVATE
    WGR_PREVIEW=$<BOOL:${WGR_PREVIEW}>
    WGR_DEFAULT_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/models/hand_landmarker.task")

include(CTest)
if(BUILD_TESTING)
    # Each test lists its executable, CTest name and source files.
    function(add_wgr_test target test_name)
        add_executable(${target} ${ARGN})
        target_include_directories(${target} PRIVATE include)
        target_compile_features(${target} PRIVATE cxx_std_23)
        add_test(NAME ${test_name} COMMAND ${target})
    endfunction()

    add_wgr_test(wgr_hyprland_reply_test hyprland_reply tests/hyprland_reply.cpp src/hyprland_reply.cpp)
    add_wgr_test(wgr_hyprland_ipc_test hyprland_ipc tests/hyprland_ipc.cpp src/hyprland_ipc.cpp)
    set_tests_properties(hyprland_ipc PROPERTIES TIMEOUT 5)
    add_wgr_test(wgr_frame_stats_test frame_stats tests/frame_stats.cpp)
    add_wgr_test(wgr_tracking_test tracking_logic tests/tracking.cpp)
    add_wgr_test(wgr_gesture_test gesture_logic tests/gestures.cpp src/pose.cpp)
    add_wgr_test(wgr_window_test window_control_logic tests/window_control.cpp)
    add_wgr_test(wgr_gesture_control_test gesture_to_window tests/gesture_control.cpp src/pose.cpp)

    add_test(NAME cli_help COMMAND wgr --help)
    # Parse both flags before --help exits without opening a camera or connecting to Hyprland.
    add_test(NAME cli_window_control_args COMMAND wgr --window-control --stats --help)
    add_test(NAME cli_fixed_fps COMMAND wgr --camera 1 --fps 30 --fixed-fps --window-control --help)
    set_tests_properties(cli_fixed_fps PROPERTIES PASS_REGULAR_EXPRESSION "Usage: wgr .*--fixed-fps")
    add_test(NAME cli_version COMMAND wgr -h)
    string(REPLACE "." "[.]" version_pattern "${PROJECT_VERSION}")
    set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "^WGR ${version_pattern} ")
    add_test(NAME cli_invalid_camera COMMAND wgr --camera -1)
    set_tests_properties(cli_invalid_camera PROPERTIES WILL_FAIL TRUE)
    add_test(NAME cli_missing_value COMMAND wgr --fps)
    set_tests_properties(cli_missing_value PROPERTIES WILL_FAIL TRUE)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/models/hand_landmarker.task")
        add_test(NAME mediapipe_smoke COMMAND wgr --self-test)
    endif()
endif()
