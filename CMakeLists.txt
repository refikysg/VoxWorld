cmake_minimum_required(VERSION 3.20)
project(VoxWorld LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Win32 subsystem
set(CMAKE_WIN32_EXECUTABLE ON)

# Source layout
#   app/          entry point, camera
#   render/       Direct3D 11 renderer, shaders, texture atlas
#   world/        terrain generation, chunks, meshing, foliage
#   core/         small shared utilities (thread pool)
#   third_party/  vendored single-header libraries
#
# Every directory is on the include path, so headers are included by bare name
# ("Chunk.h") regardless of which folder the including file lives in.
set(VOX_SOURCES
    src/app/Main.cpp
    src/app/Camera.cpp
    src/render/Renderer.cpp
    src/render/TextureAtlas.cpp
    src/world/BlockPalette.cpp
    src/world/Chunk.cpp
    src/world/ChunkMesh.cpp
    src/world/Foliage.cpp
    src/world/TerrainGenerator.cpp
    src/world/WorldManager.cpp
)

add_executable(VoxWorld WIN32 ${VOX_SOURCES})

target_include_directories(VoxWorld PRIVATE
    src
    src/app
    src/core
    src/render
    src/world
    src/third_party
)

# Link DirectX and Win32 libraries
target_link_libraries(VoxWorld PRIVATE
    d3d11
    d3dcompiler
    dxgi
    dxguid
)

# Compiler-specific flags
if (MSVC)
    target_compile_options(VoxWorld PRIVATE /W4 /permissive-)
else()
    target_compile_options(VoxWorld PRIVATE -Wall -Wextra)
endif()
