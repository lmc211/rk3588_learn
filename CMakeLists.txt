cmake_minimum_required(VERSION 3.10)
project(RK3588_NVR)

set(CMAKE_CXX_STANDARD 11)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)
include_directories(/usr/include/rockchip)
include_directories(/usr/include/rga)


set(SOURCE_FILES src/main.cpp src/MPPEncoder.cpp src/V4L2Capture.cpp src/RTPSender.cpp src/RGAHandler.cpp src/NPUHandler.cpp src/RetinaFace.cpp src/RTSPServer.cpp)

add_executable(nvr_main ${SOURCE_FILES})

target_link_libraries(nvr_main rockchip_mpp rga pthread rknnrt)