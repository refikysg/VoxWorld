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

private:
    static uint64_t ChunkKey(int cx, int cz) {
        return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) |
                static_cast<uint64_t>(static_cast<uint32_t>(cz));
    }

    struct LoadedChunk {
        std::unique_ptr<Chunk> chunk;
        ChunkGPUData           gpuData;
    };

    struct CompletedMesh {
        std::unique_ptr<Chunk> chunk;
        ChunkMeshData          meshData;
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
};
