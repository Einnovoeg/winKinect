cmake_minimum_required(VERSION 3.20)

set(KINECT_PROJECT_VERSION "1.0.0")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" KINECT_VERSION_FILE LIMIT_COUNT 1)
    if(KINECT_VERSION_FILE)
        string(STRIP "${KINECT_VERSION_FILE}" KINECT_PROJECT_VERSION)
    endif()
endif()

project(winKinect VERSION ${KINECT_PROJECT_VERSION} LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Windows")
    message(FATAL_ERROR "winKinect must be configured for a Windows target. Current system: ${CMAKE_SYSTEM_NAME}")
endif()

add_executable(winKinect WIN32
    src/main.cpp
    src/portable_runtime.cpp
    src/gui/app.cpp
    src/backends/frame_export.cpp
    src/backends/kinect_v1_backend.cpp
    src/backends/kinect_v2_backend.cpp
    src/backends/video_encoder.cpp
    src/backends/virtual_camera.cpp
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_win32.cpp
    third_party/imgui/backends/imgui_impl_opengl2.cpp
    resources.rc
)

target_include_directories(winKinect PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/backends"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/gui"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui/backends"
)

target_compile_definitions(winKinect PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    KINECT_APP_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(winKinect PRIVATE
    opengl32
    shell32
    comctl32
    mfplat
    mf
    mfreadwrite
    mfuuid
    setupapi
    dwmapi
    ole32
    uuid
)

set_target_properties(winKinect PROPERTIES
    OUTPUT_NAME "winKinect"
)

if(MSVC)
    target_compile_options(winKinect PRIVATE /W4 /permissive-)
else()
    target_compile_options(winKinect PRIVATE -Wall -Wextra -Wpedantic)
    target_link_options(winKinect PRIVATE -static -static-libgcc -static-libstdc++)
endif()
