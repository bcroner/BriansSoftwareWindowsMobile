cmake_minimum_required(VERSION 3.20)
project(BriansSoftwareWindowsMobile VERSION 0.7.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(BSWM_SANITIZE "Build with address and undefined-behavior checks" OFF)
option(BSWM_WERROR "Treat warnings in this project as errors" OFF)

include(CTest)
include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
find_package(CURL REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2>=2.0.18)
pkg_check_modules(SDL2_MIXER REQUIRED IMPORTED_TARGET SDL2_mixer)
pkg_check_modules(SDL2_IMAGE REQUIRED IMPORTED_TARGET SDL2_image)
# Homebrew's package file does not name the folder this library is in.
find_library(SDL2_MIXER_LIBRARY NAMES SDL2_mixer HINTS ${SDL2_MIXER_LIBRARY_DIRS} ${SDL2_LIBRARY_DIRS} ${SDL2_MIXER_LIBDIR} REQUIRED)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    pkg_check_modules(SYSTEMD IMPORTED_TARGET libsystemd>=240)
    if(NOT SYSTEMD_FOUND)
        message(WARNING "libsystemd not found: calls, texts, Wi-Fi and Bluetooth control are left out")
    endif()
endif()

# Dear ImGui: a copy in ThirdParty/imgui if there is one, else this exact commit.
set(IMGUI_COMMIT f1cc2ae15e53a861a874c3034aae6798fde194ab) # v1.92.9b
set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/imgui)
if(NOT EXISTS ${IMGUI_DIR}/imgui.cpp)
    include(FetchContent)
    FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG ${IMGUI_COMMIT} SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(imgui)
    set(IMGUI_DIR ${imgui_SOURCE_DIR})
endif()
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/deps/BriansSoftwareNet/src/bs_net.c)
    message(FATAL_ERROR "BriansSoftwareNet is missing. Run: git submodule update --init")
endif()

add_library(bswm_options INTERFACE)
target_compile_options(bswm_options INTERFACE -Wall -Wextra $<$<BOOL:${BSWM_WERROR}>:-Werror>)
if(BSWM_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

# Everything that needs no screen, so it can be tested by itself.
add_library(bswm_core STATIC
    src/core/clock.cpp
    src/core/expression.cpp
    src/core/html.cpp
    src/core/http.cpp
    src/core/json.cpp
    src/core/mail.cpp
    src/core/process.cpp
    src/core/settings.cpp
    src/core/sha256.cpp
    src/core/sheet.cpp
    src/core/slides.cpp
    src/core/storage.cpp
    src/core/tasks.cpp
    src/core/text.cpp
    src/hal/device.cpp
    src/hal/linux_dbus_telephony_hal.cpp
    src/hal/radio_service.cpp
    src/hal/telephony_common.cpp
    src/shell/action_center.cpp
    src/shell/all_apps_drawer.cpp
    src/shell/app_switcher.cpp
    src/shell/live_tile_grid.cpp
    src/shell/lock_screen.cpp)
target_include_directories(bswm_core PUBLIC include)
target_compile_definitions(bswm_core PUBLIC BSWM_VERSION="${PROJECT_VERSION}" BSWM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(bswm_core PUBLIC CURL::libcurl Threads::Threads PRIVATE bswm_options)
if(SYSTEMD_FOUND)
    target_compile_definitions(bswm_core PRIVATE BSWM_HAVE_SDBUS)
    target_link_libraries(bswm_core PUBLIC PkgConfig::SYSTEMD)
endif()

add_library(bswm_bs_net STATIC deps/BriansSoftwareNet/src/bs_net.c)
target_include_directories(bswm_bs_net PUBLIC deps/BriansSoftwareNet/include)
add_library(bswm_net STATIC src/net/win_mobile_net_bridge.cpp)
target_link_libraries(bswm_net PUBLIC bswm_core bswm_bs_net PRIVATE bswm_options)

add_library(bswm_imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer2.cpp
    ${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp)
target_include_directories(bswm_imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends ${IMGUI_DIR}/misc/cpp)
target_link_libraries(bswm_imgui PUBLIC PkgConfig::SDL2)

add_executable(bswm-shell
    src/main.cpp
    src/shell/shell_app.cpp
    src/ui/audio.cpp
    src/ui/keyboard.cpp
    src/ui/texture.cpp
    src/ui/widgets.cpp
    src/apps/browser.cpp
    src/apps/builtin_apps.cpp
    src/apps/calculator.cpp
    src/apps/camera.cpp
    src/apps/clock.cpp
    src/apps/dialer.cpp
    src/apps/document_app.cpp
    src/apps/files.cpp
    src/apps/mail.cpp
    src/apps/maps.cpp
    src/apps/messaging.cpp
    src/apps/music.cpp
    src/apps/office.cpp
    src/apps/settings.cpp
    src/apps/store.cpp
    src/apps/terminal.cpp)
target_link_libraries(bswm-shell PRIVATE bswm_options bswm_core bswm_net bswm_imgui
    PkgConfig::SDL2_MIXER ${SDL2_MIXER_LIBRARY} PkgConfig::SDL2_IMAGE $<$<PLATFORM_ID:Linux>:util>)

install(TARGETS bswm-shell RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/store.list DESTINATION ${CMAKE_INSTALL_DATADIR}/bswm)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
