cmake_minimum_required(VERSION 3.16)

project(BackroomsLiminal LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

# Keep the runtime self-contained on Windows (no redistributable needed).
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ---- Vendored dependencies (from the course environment package) ----
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glfw EXCLUDE_FROM_ALL)

add_library(glad STATIC third_party/glad/src/glad.c)
target_include_directories(glad PUBLIC third_party/glad/include)

# ---- Application ----
add_executable(BackroomsLiminal
    src/main.cpp
    src/World.cpp
    src/ProceduralTextures.cpp
    src/Ui.cpp
)

target_include_directories(BackroomsLiminal PRIVATE
    include
    src
    third_party/glm
    third_party/glad/include
    third_party/glfw/include
)

target_compile_definitions(BackroomsLiminal PRIVATE
    GLM_FORCE_XYZW_ONLY
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

target_link_libraries(BackroomsLiminal PRIVATE glfw glad opengl32)

if(MSVC)
    target_compile_options(BackroomsLiminal PRIVATE /W3 /utf-8 /permissive-)
endif()

# Shaders are read from disk at runtime. Copy them next to the executable so
# the program works regardless of the caller's working directory.
add_custom_command(TARGET BackroomsLiminal POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/shaders"
            "$<TARGET_FILE_DIR:BackroomsLiminal>/shaders"
)

source_group(TREE "${CMAKE_SOURCE_DIR}" FILES
    src/main.cpp src/World.cpp src/ProceduralTextures.cpp src/Ui.cpp
    include/Camera.h include/Shader.h
)
