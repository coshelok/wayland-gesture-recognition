cmake_minimum_required(VERSION 3.20)
project(WGR VERSION 0.0.3 LANGUAGES CXX)

find_package(OpenCV REQUIRED COMPONENTS core videoio highgui imgproc dnn)

add_executable(wgr src/main.cpp src/camera.cpp src/palm_detector.cpp src/hand_pose.cpp)
target_compile_features(wgr PRIVATE cxx_std_23)
set_target_properties(wgr PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(wgr PRIVATE include ${OpenCV_INCLUDE_DIRS})
target_link_libraries(wgr PRIVATE ${OpenCV_LIBS})

include(CTest)
if(BUILD_TESTING)
    add_test(NAME cli_help COMMAND wgr --help)
    add_test(NAME cli_invalid_camera COMMAND wgr --camera -1)
    set_tests_properties(cli_invalid_camera PROPERTIES WILL_FAIL TRUE)
    add_test(NAME cli_missing_value COMMAND wgr --fps)
    set_tests_properties(cli_missing_value PROPERTIES WILL_FAIL TRUE)
endif()
