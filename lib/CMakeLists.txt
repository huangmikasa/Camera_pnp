cmake_minimum_required(VERSION 3.10)
project(02)

set(CMAKE_CXX_STANDARD 17)

# 找到 OpenCV
find_package(OpenCV REQUIRED)

# 添加库
add_library(camera_lib STATIC
    src/Camera.cpp
    src/PnPSolver.cpp
)

# 添加头文件路径
target_include_directories(camera_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${OpenCV_INCLUDE_DIRS}
    /opt/MVS/include
)

# 链接 OpenCV 和海康 SDK
target_link_libraries(camera_lib PUBLIC
    ${OpenCV_LIBS}
    /opt/MVS/lib/64/libMvCameraControl.so
)