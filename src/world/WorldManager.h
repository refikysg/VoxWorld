#pragma once

#include "Renderer.h"
#include "Camera.h"
#include "Chunk.h"
#include "ThreadPool.h"
#include "FastNoiseLite.h"
#include "WorldBlocks.h"

#include <atomic>
#include <unordered_map>
#include <unordered_set>
#include <queue>
#include <mutex>
#include <memory>
#include <cstdint>

class WorldManager {
public:
    WorldManager(Renderer& renderer, int renderDistance = 14);
    ~WorldManager();

    void Update(const Camera& camera);
    void Render(Renderer& renderer);

    int GetLoadedChunkCount() const { return static_cast<int>(m_loadedChunks.size()); }
    int GetPendingCount() const { return static_cast<int>(m_pendingChunks.size()); }
    int GetRenderDistance() const { return m_renderDistance; }

    // ---- Block editing ---------------------------------------------------
    // The only way to create block light: place a Torch or Glowstone.  A
    // broken block can also open a shaft or a tunnel, which then changes the
    // skylight flood fill around it.
    BlockType GetBlockAt(int wx, int wy, int wz) const;
    bool PlaceBlock(int wx, int wy, int wz, BlockType type);
    bool BreakBlock(int wx, int wy, int wz);
    bool PlaceBlockAtCursor(const Camera& camera, BlockType type, int reach = 7);
    bool BreakBlockAtCursor(const Camera& camera, int reach = 7);

    // Debug/console helpers: the solid block under the crosshair, the empty
    // cell in front of it, and the packed light channel of any world cell.
    bool GetTarget(const Camera& camera, int reach, BlockPos& hit,
                   BlockPos& face, BlockType& type) const;
    uint8_t GetPackedLightAt(int wx, int wy, int wz) const;

    // A QA frame is "settled" once every chunk inside the circle of radius
    // (renderDistance - 1) exists.  Derived from the render distance instead
    // of a hard-coded count, so screenshots work at any distance setting.
    int GetRequiredChunkCount() const {
        int radius = m_renderDistance - 1;
        if (radius < 1) radius = 1;
        return 3 * radius * radius;
    }

private:
    static uint64_t ChunkKey(int cx, int cz) {
        return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) |
                static_cast<uint64_t>(static_cast<uint32_t>(cz));
    }

    struct LoadedChunk {
        std::unique_ptr<Chunk> chunk;
        ChunkGPUData           gpuData;
        ChunkGPUData           foliageNear;   // full detail, near player
        ChunkGPUData           foliageFar;    // coarse detail, distance culled
        uint32_t               paletteVersion = 0; // BlockPalette::Version() used
    };

    struct CompletedMesh {
        std::unique_ptr<Chunk> chunk;
        ChunkMeshData          meshData;
        ChunkMeshData          foliageNear;
        ChunkMeshData          foliageFar;
        uint32_t               editVersion = 0;
    };

    void RequestChunkLoads(int playerCX, int playerCZ);
    void ProcessCompletedMeshes(Renderer& renderer, int maxUploads);
    void UnloadDistantChunks(int playerCX, int playerCZ);

    // ---- Edit + light plumbing ------------------------------------------
    std::shared_ptr<const EditMap> CurrentEdits() const;
    bool Raycast(const Camera& camera, int reach, BlockPos& hit, BlockPos& place) const;
    bool EditBlock(int wx, int wy, int wz, BlockType type);
    void RelightAround(int wx, int wy, int wz);
    void RelightChunk(LoadedChunk& lc, const EditMap& edits);
    static bool EditsNearChunk(const EditMap& edits, int cx, int cz);

    // Remeshes a few chunks whose colours were built with an older palette,
    // nearest first, so a preset switch restyles the visible world in about a
    // frame's worth of budget instead of one long stall.
    void RefreshPaletteChunks(Renderer& renderer);

    Renderer& m_renderer;

    std::unordered_map<uint64_t, LoadedChunk> m_loadedChunks;
    std::unordered_set<uint64_t>              m_pendingChunks;

    std::mutex                   m_completedMutex;
    std::queue<CompletedMesh>    m_completedMeshes;

    // Copy-on-write edit overlay: workers keep the snapshot they started
    // with, so no lock is needed while generating or lighting a chunk.
    mutable std::mutex             m_editMutex;
    std::shared_ptr<const EditMap> m_edits;
    std::atomic<uint32_t>          m_editVersion{0};

    ThreadPool m_threadPool;
    TerrainGenerator m_terrain;
    int        m_renderDistance;

    int m_lastPlayerCX = 0x7FFFFFFF;
    int m_lastPlayerCZ = 0x7FFFFFFF;

    // Foliage is split into two distance buckets per frame.  Reusing the
    // vectors avoids reallocating every frame as the camera moves.
    std::vector<ChunkGPUData> m_foliageNear;
    std::vector<ChunkGPUData> m_foliageFar;
    void RebuildFoliageBatches(Renderer& renderer);
};
