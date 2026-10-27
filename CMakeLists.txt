cmake_minimum_required(VERSION 3.20)
project(VoxWorld LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Source layout
#   app/          entry point, camera
#   render/       Direct3D 11 renderer, shaders, texture atlas
#   world/        terrain generation, palette, chunks, meshing, foliage
#   core/         small shared utilities (thread pool)
#   third_party/  vendored single-header libraries
#
# Every directory is on the include path, so headers are included by bare name
# ("Chunk.h") regardless of which folder the including file lives in.
set(VOX_INCLUDE_DIRS
    src
    src/app
    src/core
    src/render
    src/world
    src/third_party
)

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

# ---- Game (Win32 subsystem: no console window) -----------------------------
add_executable(VoxWorld WIN32 ${VOX_SOURCES})
target_include_directories(VoxWorld PRIVATE ${VOX_INCLUDE_DIRS})
target_link_libraries(VoxWorld PRIVATE
    d3d11
    d3dcompiler
    dxgi
    dxguid
)

# ---- Headless world probe (console) ----------------------------------------
add_executable(WorldProbe
    tools/WorldProbe.cpp
    src/world/TerrainGenerator.cpp
)
target_include_directories(WorldProbe PRIVATE ${VOX_INCLUDE_DIRS})

# ---- Concurrency / determinism check (console) -----------------------------
add_executable(ChunkCheck
    tools/ChunkCheck.cpp
    src/world/BlockPalette.cpp
    src/world/Chunk.cpp
    src/world/ChunkMesh.cpp
    src/world/Foliage.cpp
    src/world/TerrainGenerator.cpp
)
target_include_directories(ChunkCheck PRIVATE ${VOX_INCLUDE_DIRS})

# Compiler-specific flags
if (MSVC)
    foreach(target VoxWorld WorldProbe ChunkCheck)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    endforeach()
else()
    foreach(target VoxWorld WorldProbe ChunkCheck)
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endforeach()
endif()
