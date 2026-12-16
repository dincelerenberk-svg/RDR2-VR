cmake_minimum_required(VERSION 3.20)
project(RDR2VR C CXX)
set(CMAKE_CXX_STANDARD 17)

include(FetchContent)
FetchContent_Declare(minhook GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git GIT_TAG master)
FetchContent_Declare(openxr  GIT_REPOSITORY https://github.com/KhronosGroup/OpenXR-SDK.git GIT_TAG release-1.1.43)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(DYNAMIC_LOADER OFF CACHE BOOL "" FORCE)        # OpenXR yukleyici .asi icine gomulur
FetchContent_MakeAvailable(minhook openxr)

# Resmi ScriptHookRDR2 SDK'si GEREKMEZ: src/shook.h kendi baglayicimiz
add_library(RDR2VR SHARED
    src/main.cpp src/horse.cpp src/pose_source.cpp src/vr_runtime.cpp src/d3d12_hook.cpp src/kinect.cpp)
# Kinect v2 SDK varsa Kinect destegi derlenir (yoksa kinect.cpp bos calisir)
set(KINECT_INC "$ENV{KINECTSDK20_DIR}inc")
if(NOT EXISTS "${KINECT_INC}/Kinect.h")
    set(KINECT_INC "C:/Program Files/Microsoft SDKs/Kinect/v2.0_1409/inc")
endif()
if(EXISTS "${KINECT_INC}/Kinect.h")
    target_include_directories(RDR2VR PRIVATE "${KINECT_INC}")
    message(STATUS "Kinect v2 SDK bulundu: ${KINECT_INC}")
endif()
target_compile_definitions(RDR2VR PRIVATE NOMINMAX)
target_link_libraries(RDR2VR PRIVATE minhook openxr_loader d3d12 dxgi
    ${CMAKE_SOURCE_DIR}/importlib/ScriptHookRDR2.lib)   # kendi urettigimiz ice aktarma kutuphanesi
set_target_properties(RDR2VR PROPERTIES OUTPUT_NAME "RDR2-VR" SUFFIX ".asi")
