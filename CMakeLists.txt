cmake_minimum_required(VERSION 3.20)
project(WGR VERSION 0.0.1 LANGUAGES CXX)

find_package(OpenCV 4 REQUIRED COMPONENTS core videoio highgui imgproc)

add_executable(wgr src/main.cpp src/camera.cpp)
target_compile_features(wgr PRIVATE cxx_std_23)
set_target_properties(wgr PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(wgr PRIVATE include ${OpenCV_INCLUDE_DIRS})
target_link_libraries(wgr PRIVATE ${OpenCV_LIBS})
