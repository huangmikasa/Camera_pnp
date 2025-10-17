cmake_minimum_required(VERSION 3.10)
project(01)

set(CMAKE_CXX_STANDARD 17)

# 找到 OpenCV
find_package(OpenCV REQUIRED)

# 添加可执行文件
add_executable(app
    main/main.cpp
)

# 链接库
target_link_libraries(app PRIVATE
    camera_lib
    ${OpenCV_LIBS}
    /opt/MVS/lib/64/libMvCameraControl.so
    YoloVino_LIB
)

# 添加头文件路径（如果 main.cpp 用到了海康头文件）
target_include_directories(app PRIVATE
    /opt/MVS/include
)

target_include_directories(app PRIVATE
    ${CMAKE_SOURCE_DIR}/vino_task/src/YoloVino/include
)

                                