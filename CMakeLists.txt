cmake_minimum_required(VERSION 3.20)
project(BriansSoftwareWindowsMobile VERSION 0.6.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(SDL2 REQUIRED)

set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/imgui)
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer2.cpp
)

add_library(bswm_net STATIC deps/BriansSoftwareNet/src/bs_net.c src/net/WinMobileNetBridge.cpp)
target_include_directories(bswm_net PUBLIC deps/BriansSoftwareNet/include)

add_executable(bswm-shell
    src/main.cpp
    src/shell/live_tile_grid.cpp
    src/shell/action_center.cpp
    src/shell/lock_screen.cpp
    src/shell/all_apps_drawer.cpp
    src/apps/builtin_apps.cpp
    src/hal/linux_dbus_telephony_hal.cpp
    ${IMGUI_SOURCES}
)

target_include_directories(bswm-shell PRIVATE
    include
    ${SDL2_INCLUDE_DIRS}
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
)

target_link_libraries(bswm-shell PRIVATE bswm_net ${SDL2_LIBRARIES})
