cmake_minimum_required(VERSION 3.20)
project(WGR VERSION 0.0.4 LANGUAGES CXX)

option(WGR_PREVIEW "Build the optional OpenCV preview" ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(MEDIAPIPE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mediapipe" CACHE PATH "MediaPipe native SDK root")
set(MEDIAPIPE_HEADER "${MEDIAPIPE_ROOT}/include/mediapipe/tasks/c/vision/hand_landmarker/hand_landmarker.h")
set(MEDIAPIPE_LIBRARY "${MEDIAPIPE_ROOT}/mediapipe/tasks/c/libmediapipe.so")
if(NOT EXISTS "${MEDIAPIPE_HEADER}" OR NOT EXISTS "${MEDIAPIPE_LIBRARY}")
    message(FATAL_ERROR "MediaPipe SDK missing. Run bash scripts/setup_mediapipe.sh first.")
endif()

set(components core videoio imgproc)
if(WGR_PREVIEW)
    list(APPEND components highgui)
endif()
find_package(OpenCV REQUIRED COMPONENTS ${components})

add_library(mediapipe_native SHARED IMPORTED)
set_target_properties(mediapipe_native PROPERTIES
    IMPORTED_LOCATION "${MEDIAPIPE_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${MEDIAPIPE_ROOT}/include")

add_executable(wgr src/main.cpp src/camera.cpp src/hand_landmarker.cpp)
target_compile_features(wgr PRIVATE cxx_std_23)
set_target_properties(wgr PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(wgr PRIVATE include ${OpenCV_INCLUDE_DIRS})
target_link_libraries(wgr PRIVATE mediapipe_native ${OpenCV_LIBS})
target_compile_definitions(wgr PRIVATE
    WGR_PREVIEW=$<BOOL:${WGR_PREVIEW}>
    WGR_DEFAULT_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/models/hand_landmarker.task")

include(CTest)
if(BUILD_TESTING)
    add_test(NAME cli_help COMMAND wgr --help)
    add_test(NAME cli_invalid_camera COMMAND wgr --camera -1)
    set_tests_properties(cli_invalid_camera PROPERTIES WILL_FAIL TRUE)
    add_test(NAME cli_missing_value COMMAND wgr --fps)
    set_tests_properties(cli_missing_value PROPERTIES WILL_FAIL TRUE)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/models/hand_landmarker.task")
        add_test(NAME mediapipe_smoke COMMAND wgr --self-test)
    endif()
endif()
