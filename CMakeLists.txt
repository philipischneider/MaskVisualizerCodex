cmake_minimum_required(VERSION 3.24)
project(MaskVisualizerCodex LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(glfw3 CONFIG REQUIRED)
find_package(glad CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(OpenGL REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(Stb REQUIRED)

add_executable(MaskVisualizer
    src/main.cpp
    src/FolderPickerWin.cpp
)

target_include_directories(MaskVisualizer PRIVATE include)
target_include_directories(MaskVisualizer PRIVATE ${Stb_INCLUDE_DIR})

target_link_libraries(MaskVisualizer PRIVATE
    glfw
    glad::glad
    imgui::imgui
    OpenGL::GL
    glm::glm
)

if (WIN32)
    target_link_libraries(MaskVisualizer PRIVATE Ole32.lib)
endif()

# Copy shaders next to executable for runtime loading.
add_custom_command(TARGET MaskVisualizer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_SOURCE_DIR}/shaders
    $<TARGET_FILE_DIR:MaskVisualizer>/shaders
)
