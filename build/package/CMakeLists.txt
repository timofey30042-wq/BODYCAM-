cmake_minimum_required(VERSION 3.16)
project(BodycamUltra CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Vulkan SDK (заголовки)
find_package(Vulkan REQUIRED)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/source/engine/src ${Vulkan_INCLUDE_DIRS})

set(SOURCES
    source/engine/src/core.cpp
    source/engine/src/assets.cpp
    source/engine/src/geom.cpp
    source/engine/src/vk.cpp
    source/engine/src/renderer.cpp
    source/engine/src/renderer_frame.cpp
    source/engine/src/physics.cpp
    source/engine/src/anim.cpp
    source/engine/src/audio.cpp
    source/engine/src/level.cpp
    source/engine/src/game.cpp
    source/engine/src/game2.cpp
    source/engine/src/png.cpp
)
if(WIN32)
    list(APPEND SOURCES source/engine/src/platform_win.cpp)
else()
    # headless-версия для Linux-тестов: test_main.cpp как main
    add_executable(bodycam_test ${SOURCES} source/engine/src/test_main.cpp)
    target_link_libraries(bodycam_test pthread dl)
endif()

if(WIN32)
    add_executable(BodycamUltra WIN32 ${SOURCES} source/engine/src/platform_win.cpp)
    target_link_libraries(BodycamUltra PRIVATE Vulkan::Vulkan winmm user32 gdi32 shell32 ole32)
    set_target_properties(BodycamUltra PROPERTIES LINK_FLAGS "/entry:WinMainCRTStartup")
endif()
