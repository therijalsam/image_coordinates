cmake_minimum_required(VERSION 3.10)
project(ImageClickViewer)

set(CMAKE_CXX_STANDARD 17)

# SDL2 include paths
include_directories(/usr/include/SDL2)
link_directories(/usr/lib/x86_64-linux-gnu)

# ImGui
set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/imgui)
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer2.cpp
)

# ImGuiFileDialog
set(IMGUI_FILE_DIALOG_DIR ${CMAKE_CURRENT_SOURCE_DIR}/imgui_file_dialog)
set(IMGUI_FILE_DIALOG_SOURCES
    ${IMGUI_FILE_DIALOG_DIR}/ImGuiFileDialog.cpp
)

# Include directories
include_directories(
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${IMGUI_FILE_DIALOG_DIR}
)

# Add executable
add_executable(ImageClickViewer
    main.cpp
    ${IMGUI_SOURCES}
    ${IMGUI_FILE_DIALOG_SOURCES}
)

# Link SDL2 and SDL2_image
target_link_libraries(ImageClickViewer SDL2 SDL2_image SDL2main)
