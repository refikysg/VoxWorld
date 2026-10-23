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

<<<<<<< HEAD
# QA tools.  They share the game's generator and chunk code so anything
# measured or audited here matches what the game streams.
#   WorldAudit  - dungeon / cave / tree walkability audit
#   ChunkBench  - chunk generation and meshing benchmark
#   WorldDump   - byte-exact block dump for regression comparison
#   RiverStats  - how much terrain work the river pass actually costs
add_executable(WorldAudit tools/WorldAudit.cpp)
add_executable(ChunkBench tools/ChunkBench.cpp src/Chunk.cpp src/Camera.cpp)
add_executable(WorldDump tools/WorldDump.cpp src/Chunk.cpp src/Camera.cpp)
add_executable(RiverStats tools/RiverStats.cpp)

foreach(tool WorldAudit ChunkBench WorldDump RiverStats)
    target_include_directories(${tool} PRIVATE src)
    set_target_properties(${tool} PROPERTIES WIN32_EXECUTABLE FALSE)
endforeach()

# CHUNK_STATS builds print per-chunk generation statistics to stderr when
# configured with -DCMAKE_CXX_FLAGS="/DCHUNK_STATS".
target_compile_definitions(ChunkBench PRIVATE ${VOX_DEFINES})
target_compile_definitions(WorldDump PRIVATE ${VOX_DEFINES})

=======
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)
# Link DirectX and Win32 libraries
target_link_libraries(VoxWorld PRIVATE
    d3d11
    d3dcompiler
    dxgi
    dxguid
)
target_link_libraries(ChunkBench PRIVATE d3d11 dxguid)
target_link_libraries(WorldDump PRIVATE d3d11 dxguid)

# Compiler-specific flags
if (MSVC)
    target_compile_options(VoxWorld PRIVATE /W4 /permissive-)
else()
    target_compile_options(VoxWorld PRIVATE -Wall -Wextra)
endif()
