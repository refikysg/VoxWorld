#pragma once

#include "Renderer.h"
#include "Camera.h"
#include "Chunk.h"
#include "ThreadPool.h"
#include "FastNoiseLite.h"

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
    };

    struct CompletedMesh {
        std::unique_ptr<Chunk> chunk;
        ChunkMeshData          meshData;
        ChunkMeshData          foliageNear;
        ChunkMeshData          foliageFar;
    };

    void RequestChunkLoads(int playerCX, int playerCZ);
    void ProcessCompletedMeshes(Renderer& renderer, int maxUploads);
    void UnloadDistantChunks(int playerCX, int playerCZ);
    void GatherLights(const Camera& camera);

    Renderer& m_renderer;

    std::unordered_map<uint64_t, LoadedChunk> m_loadedChunks;
    std::unordered_set<uint64_t>              m_pendingChunks;

    std::mutex                   m_completedMutex;
    std::queue<CompletedMesh>    m_completedMeshes;

    ThreadPool m_threadPool;
    WorldNoise m_worldNoise;
    int        m_renderDistance;

    int m_lastPlayerCX = 0x7FFFFFFF;
    int m_lastPlayerCZ = 0x7FFFFFFF;

    // Foliage is split into two distance buckets per frame.  Reusing the
    // vectors avoids reallocating every frame as the camera moves.
    std::vector<ChunkGPUData> m_foliageNear;
    std::vector<ChunkGPUData> m_foliageFar;
    void RebuildFoliageBatches(Renderer& renderer);
};
