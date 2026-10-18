cmake_minimum_required(VERSION 3.20)
project(VoxWorld LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Win32 subsystem
set(CMAKE_WIN32_EXECUTABLE ON)

add_executable(VoxWorld WIN32
    src/Main.cpp
    src/Renderer.cpp
    src/Camera.cpp
    src/Chunk.cpp
    src/WorldManager.cpp
)

target_include_directories(VoxWorld PRIVATE src)

# Link DirectX and Win32 libraries
target_link_libraries(VoxWorld PRIVATE
    d3d11
    d3dcompiler
    dxgi
    dxguid
)

# Copy shaders to output directory
add_custom_command(TARGET VoxWorld POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/shaders"
    "$<TARGET_FILE_DIR:VoxWorld>/shaders"
)

# Compiler-specific flags
if (MSVC)
    target_compile_options(VoxWorld PRIVATE /W4 /permissive-)
else()
    target_compile_options(VoxWorld PRIVATE -Wall -Wextra)
endif()
