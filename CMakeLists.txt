cmake_minimum_required(VERSION 3.20)
project(WGR VERSION 0.0.66 LANGUAGES C CXX)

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
    add_executable(wgr_hyprland_reply_test tests/hyprland_reply.cpp src/hyprland_reply.cpp)
    target_include_directories(wgr_hyprland_reply_test PRIVATE include)
    target_compile_features(wgr_hyprland_reply_test PRIVATE cxx_std_23)
    add_test(NAME hyprland_reply COMMAND wgr_hyprland_reply_test)
    add_executable(wgr_hyprland_ipc_test tests/hyprland_ipc.cpp src/hyprland_ipc.cpp)
    target_include_directories(wgr_hyprland_ipc_test PRIVATE include)
    target_compile_features(wgr_hyprland_ipc_test PRIVATE cxx_std_23)
    add_test(NAME hyprland_ipc COMMAND wgr_hyprland_ipc_test)
    set_tests_properties(hyprland_ipc PROPERTIES TIMEOUT 5)
    add_executable(wgr_frame_stats_test tests/frame_stats.cpp)
    target_include_directories(wgr_frame_stats_test PRIVATE include)
    target_compile_features(wgr_frame_stats_test PRIVATE cxx_std_23)
    add_test(NAME frame_stats COMMAND wgr_frame_stats_test)
    add_executable(wgr_tracking_test tests/tracking.cpp)
    target_include_directories(wgr_tracking_test PRIVATE include)
    target_compile_features(wgr_tracking_test PRIVATE cxx_std_23)
    add_test(NAME tracking_logic COMMAND wgr_tracking_test)
    add_executable(wgr_gesture_test tests/gestures.cpp src/pose.cpp)
    target_include_directories(wgr_gesture_test PRIVATE include)
    target_compile_features(wgr_gesture_test PRIVATE cxx_std_23)
    add_test(NAME gesture_logic COMMAND wgr_gesture_test)
    add_executable(wgr_window_test tests/window_control.cpp)
    target_include_directories(wgr_window_test PRIVATE include)
    target_compile_features(wgr_window_test PRIVATE cxx_std_23)
    add_test(NAME window_control_logic COMMAND wgr_window_test)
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
