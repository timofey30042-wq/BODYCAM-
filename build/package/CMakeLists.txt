cmake_minimum_required(VERSION 3.16)
project(BodycamUltra CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Vulkan SDK (заголовки)
find_package(Vulkan REQUIRED)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/engine/src ${Vulkan_INCLUDE_DIRS})

set(SOURCES
    engine/src/core.cpp
    engine/src/assets.cpp
    engine/src/geom.cpp
    engine/src/vk.cpp
    engine/src/renderer.cpp
    engine/src/renderer_frame.cpp
    engine/src/physics.cpp
    engine/src/anim.cpp
    engine/src/audio.cpp
    engine/src/level.cpp
    engine/src/game.cpp
    engine/src/game2.cpp
    engine/src/png.cpp
)
if(WIN32)
    list(APPEND SOURCES engine/src/platform_win.cpp)
else()
    # headless-версия для Linux-тестов: test_main.cpp как main
    add_executable(bodycam_test ${SOURCES} engine/src/test_main.cpp)
    target_link_libraries(bodycam_test pthread dl)
endif()

if(WIN32)
    add_executable(BodycamUltra WIN32 ${SOURCES} engine/src/platform_win.cpp)
    target_link_libraries(BodycamUltra PRIVATE Vulkan::Vulkan winmm user32 gdi32 shell32 ole32)
    set_target_properties(BodycamUltra PROPERTIES LINK_FLAGS "/entry:WinMainCRTStartup")
endif()
