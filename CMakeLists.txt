cmake_minimum_required(VERSION 3.20)

# Single source of truth for the project version (also surfaced in the window
# title).  Bump VERSION, CHANGELOG.md and README.md together.
get_filename_component(VOX_VERSION_FILE "${CMAKE_CURRENT_LIST_DIR}/VERSION" ABSOLUTE)
file(STRINGS "${VOX_VERSION_FILE}" VOX_VERSION LIMIT_COUNT 1)
string(STRIP "${VOX_VERSION}" VOX_VERSION)

project(VoxWorld VERSION ${VOX_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Headless QA tools are opt-in and excluded from the default build.  They are
# development-only, so a normal build stays fast and build/Release contains
# nothing but the game.  Enable with:
#   cmake -S . -B build -DVOX_BUILD_QA_TOOLS=ON
#   cmake --build build --config Release --target ChunkCheck
option(VOX_BUILD_QA_TOOLS "Build the headless QA tools (WorldProbe, ChunkCheck, LightCheck)" OFF)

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
    src/app/Console.cpp
    src/render/ConsoleOverlay.cpp
    src/render/Renderer.cpp
    src/render/TextureAtlas.cpp
    src/world/BlockPalette.cpp
    src/world/Chunk.cpp
    src/world/ChunkLight.cpp
    src/world/ChunkMesh.cpp
    src/world/Foliage.cpp
    src/world/FoliageModels.cpp
    src/world/TerrainGenerator.cpp
    src/world/VoxelLight.cpp
    src/world/WorldManager.cpp
)

# ---- Game (Win32 subsystem: no console window) -----------------------------
add_executable(VoxWorld WIN32 ${VOX_SOURCES})
target_include_directories(VoxWorld PRIVATE ${VOX_INCLUDE_DIRS})
target_compile_definitions(VoxWorld PRIVATE VOX_VERSION="${VOX_VERSION}")
target_link_libraries(VoxWorld PRIVATE
    d3d11
    d3dcompiler
    dxgi
    dxguid
)

set(VOX_TARGETS VoxWorld)

if (VOX_BUILD_QA_TOOLS)
    # QA binaries go to build/qa/<config>, never next to the game.
    set(VOX_QA_OUTPUT_DIR "${CMAKE_BINARY_DIR}/qa/$<CONFIG>")

    # ---- Headless world probe (console) -----------------------------------
    add_executable(WorldProbe EXCLUDE_FROM_ALL
        tools/WorldProbe.cpp
        src/world/TerrainGenerator.cpp
    )
    target_include_directories(WorldProbe PRIVATE ${VOX_INCLUDE_DIRS})
    set_target_properties(WorldProbe PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${VOX_QA_OUTPUT_DIR}")

    # ---- Concurrency / determinism check (console) ------------------------
    add_executable(ChunkCheck EXCLUDE_FROM_ALL
        tools/ChunkCheck.cpp
        src/world/BlockPalette.cpp
        src/world/Chunk.cpp
        src/world/ChunkLight.cpp
        src/world/ChunkMesh.cpp
        src/world/Foliage.cpp
        src/world/FoliageModels.cpp
        src/world/TerrainGenerator.cpp
        src/world/VoxelLight.cpp
    )
    target_include_directories(ChunkCheck PRIVATE ${VOX_INCLUDE_DIRS})
    set_target_properties(ChunkCheck PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${VOX_QA_OUTPUT_DIR}")

    # ---- Voxel light model check (console) --------------------------------
    add_executable(LightCheck EXCLUDE_FROM_ALL
        tools/LightCheck.cpp
        src/world/BlockPalette.cpp
        src/world/Chunk.cpp
        src/world/ChunkLight.cpp
        src/world/ChunkMesh.cpp
        src/world/Foliage.cpp
        src/world/FoliageModels.cpp
        src/world/TerrainGenerator.cpp
        src/world/VoxelLight.cpp
    )
    target_include_directories(LightCheck PRIVATE ${VOX_INCLUDE_DIRS})
    set_target_properties(LightCheck PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${VOX_QA_OUTPUT_DIR}")

    list(APPEND VOX_TARGETS WorldProbe ChunkCheck LightCheck)
endif()

# Compiler-specific flags
if (MSVC)
    foreach(target ${VOX_TARGETS})
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    endforeach()
else()
    foreach(target ${VOX_TARGETS})
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endforeach()
endif()
