cmake_minimum_required(VERSION 3.22)
project(IIPavlovMenu LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/vendor/imgui)

add_library(IIPavlovMenu SHARED
    native/xr_overlay.cpp
    native/menu_ui.cpp
    native/menu_mods.cpp
    native/ue_sdk.cpp
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp
)

target_include_directories(IIPavlovMenu PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/native
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/openxr
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
)

target_compile_options(IIPavlovMenu PRIVATE
    -O2
    -fvisibility=hidden
    -fvisibility-inlines-hidden
    -ffunction-sections
    -fdata-sections
    -Wall
    -Wextra
    -Wno-unused-parameter
    -Wno-missing-field-initializers
    -Wno-deprecated-declarations
)

target_link_options(IIPavlovMenu PRIVATE
    -Wl,--exclude-libs,ALL
    -Wl,--gc-sections
)

target_link_libraries(IIPavlovMenu PRIVATE
    GLESv3
    EGL
    vulkan
    android
    log
    dl
    m
)
