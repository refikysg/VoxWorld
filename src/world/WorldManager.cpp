#include "WorldManager.h"
#include <algorithm>
#include <cmath>
#include <vector>

WorldManager::WorldManager(Renderer& renderer, int renderDistance)
    : m_renderer(renderer), m_renderDistance(renderDistance)
{
    m_worldNoise.Initialize(1337);
}

WorldManager::~WorldManager() {
    // ThreadPool destructor will stop workers and join
}

void WorldManager::Update(const Camera& camera) {
    DirectX::XMFLOAT3 pos = camera.GetPosition();
    int playerCX = static_cast<int>(std::floor(pos.x / CHUNK_SIZE_X));
    int playerCZ = static_cast<int>(std::floor(pos.z / CHUNK_SIZE_Z));

    // Check if player moved to a new chunk
    if (playerCX != m_lastPlayerCX || playerCZ != m_lastPlayerCZ) {
        m_lastPlayerCX = playerCX;
        m_lastPlayerCZ = playerCZ;

        RequestChunkLoads(playerCX, playerCZ);
        UnloadDistantChunks(playerCX, playerCZ);
    }

    // Let the renderer boost the handheld light while underground.
    float riverFactor = 0.0f;
    float surfaceHeight = m_worldNoise.GetSurfaceHeight(pos.x, pos.z, riverFactor);
    m_renderer.SetUnderground(pos.y < surfaceHeight - 2.0f);

    GatherLights(camera);
}

void WorldManager::GatherLights(const Camera& camera) {
    DirectX::XMFLOAT3 eye = camera.GetPosition();

    struct Candidate {
        VoxelLight light;
        float      distSq;
    };
    std::vector<Candidate> candidates;
    candidates.reserve(64);

    // Emissive blocks are baked into chunk data, so the renderer only needs
    // the handful of sources near the camera each frame.
    constexpr float MAX_LIGHT_DIST_SQ = 56.0f * 56.0f;
    for (const auto& [key, lc] : m_loadedChunks) {
        for (const VoxelLight& light : lc.chunk->GetLights()) {
            float dx = light.position.x - eye.x;
            float dy = light.position.y - eye.y;
            float dz = light.position.z - eye.z;
            float distSq = dx * dx + dy * dy + dz * dz;
            if (distSq < MAX_LIGHT_DIST_SQ)
                candidates.push_back({light, distSq});
        }
    }

    std::sort(candidates.begin(), candidates.end(),
        [](const Candidate& a, const Candidate& b) { return a.distSq < b.distSq; });

    std::vector<VoxelLight> nearest;
    nearest.reserve(MAX_POINT_LIGHTS - 1);
    for (const Candidate& candidate : candidates) {
        if (static_cast<int>(nearest.size()) >= MAX_POINT_LIGHTS - 1) break;
        nearest.push_back(candidate.light);
    }
    m_renderer.SetPointLights(nearest);
}

void WorldManager::Render(Renderer& renderer) {
    // Process completed meshes (GPU upload) - 8 uploads per frame for fast streaming
    // Uploads are cheap now (a chunk meshes in ~4 ms on a worker), so drain
    // far more per frame.  This is what stops visible gaps appearing when the
    // player glides quickly into fresh terrain.
    ProcessCompletedMeshes(renderer, 24);

    // Conservative culling: reject chunks well behind the camera.  A full
    // plane frustum test was tried but the matrix handed to DirectXMath's
    // BoundingFrustum rejected visible chunks; a dot-product test is safe and
    // still saves all geometry behind the player.
    const DirectX::XMFLOAT3 eye = renderer.GetCameraPosition();
    const DirectX::XMFLOAT3 fwd = renderer.GetCameraForward();

    // Foliage picks its detail level per chunk from the camera distance.
    // Both levels are already on the GPU, so this is only a sort of buffer
    // handles: no meshing, no allocation churn between frames.
    RebuildFoliageBatches(renderer);

    for (auto& [key, lc] : m_loadedChunks) {
        const float cx = static_cast<float>(lc.chunk->GetChunkX() * CHUNK_SIZE_X) + 8.0f;
        const float cz = static_cast<float>(lc.chunk->GetChunkZ() * CHUNK_SIZE_Z) + 8.0f;
        const float dx = cx - eye.x;
        const float dz = cz - eye.z;
        const float behind = dx * fwd.x + dz * fwd.z;
        const float side = dx * dx + dz * dz;
        if (behind < -18.0f && side > 24.0f * 24.0f) continue;
        renderer.DrawChunk(lc.gpuData);
    }
}

void WorldManager::RebuildFoliageBatches(Renderer& renderer) {
    // Share GPU buffer handles (they are owned by the chunk entries; copying
    // a ComPtr only bumps a refcount).  Detail level is chosen by distance,
    // and chunks behind the camera are skipped like the terrain is.
    const DirectX::XMFLOAT3 eye = renderer.GetCameraPosition();
    const DirectX::XMFLOAT3 fwd = renderer.GetCameraForward();

    // Detail threshold, in chunks.  Matched to the fog start distance so the
    // near/far foliage switch happens inside heavy haze, never in plain view.
    constexpr float kNearChunks = 8.0f;
    const float nearSq = (kNearChunks * CHUNK_SIZE_X) * (kNearChunks * CHUNK_SIZE_X);

    m_foliageNear.clear();
    m_foliageFar.clear();
    m_foliageNear.reserve(m_loadedChunks.size());

    for (auto& [key, lc] : m_loadedChunks) {
        const bool haveNear = lc.foliageNear.indexCount != 0;
        const bool haveFar  = lc.foliageFar.indexCount != 0;
        if (!haveNear && !haveFar) continue;

        const float cx = static_cast<float>(lc.chunk->GetChunkX() * CHUNK_SIZE_X) + 8.0f;
        const float cz = static_cast<float>(lc.chunk->GetChunkZ() * CHUNK_SIZE_Z) + 8.0f;
        const float dx = cx - eye.x;
        const float dz = cz - eye.z;
        const float distSq = dx * dx + dz * dz;
        if (dx * fwd.x + dz * fwd.z < -18.0f && distSq > 24.0f * 24.0f) continue;

        if (distSq <= nearSq && haveNear) m_foliageNear.push_back(lc.foliageNear);
        else if (haveFar)                 m_foliageFar.push_back(lc.foliageFar);
    }

    renderer.SetFoliageBatches(std::move(m_foliageNear),
                               std::move(m_foliageFar));
}

void WorldManager::RequestChunkLoads(int playerCX, int playerCZ) {
    // Build spiral-ordered list of chunks to load
    struct ChunkRequest {
        int cx, cz;
        float distSq;
    };
    std::vector<ChunkRequest> requests;

    for (int dx = -m_renderDistance; dx <= m_renderDistance; ++dx) {
        for (int dz = -m_renderDistance; dz <= m_renderDistance; ++dz) {
            // Circular render distance
            float distSq = static_cast<float>(dx * dx + dz * dz);
            if (distSq > static_cast<float>(m_renderDistance * m_renderDistance))
                continue;

            int cx = playerCX + dx;
            int cz = playerCZ + dz;
            uint64_t key = ChunkKey(cx, cz);

            if (m_loadedChunks.count(key) || m_pendingChunks.count(key))
                continue;

            requests.push_back({cx, cz, distSq});
        }
    }

    // Sort by distance (load nearest chunks first)
    std::sort(requests.begin(), requests.end(),
        [](const ChunkRequest& a, const ChunkRequest& b) {
            return a.distSq < b.distSq;
        });

    // Dispatch worker tasks
    for (auto& req : requests) {
        uint64_t key = ChunkKey(req.cx, req.cz);
        m_pendingChunks.insert(key);

        int cx = req.cx;
        int cz = req.cz;

        m_threadPool.Submit([this, cx, cz, key]() {
            // Create chunk and generate terrain (runs on worker thread)
            auto chunk = std::make_unique<Chunk>(cx, cz);
            chunk->GenerateTerrain(m_worldNoise);

            // Build mesh (CPU-side vertex/index data)
            ChunkMeshData meshData = chunk->BuildMesh(m_worldNoise);

            // Voxel foliage is meshed here too, on the same worker thread, so
            // the main thread only ever uploads buffers.
            // Both detail levels are built up front.  Switching LODs at
            // runtime then only chooses which buffer to draw, so props never
            // pop in when the camera moves.
            ChunkMeshData foliageNear = chunk->BuildFoliageMesh(Foliage::Detail::Near);
            ChunkMeshData foliageFar  = chunk->BuildFoliageMesh(Foliage::Detail::Far);

            // Push to completed queue
            {
                std::lock_guard lock(m_completedMutex);
                CompletedMesh cm;
                cm.chunk        = std::move(chunk);
                cm.meshData       = std::move(meshData);
                cm.foliageNear    = std::move(foliageNear);
                cm.foliageFar     = std::move(foliageFar);
                m_completedMeshes.push(std::move(cm));
            }
        });
    }
}

void WorldManager::ProcessCompletedMeshes(Renderer& renderer, int maxUploads) {
    int uploaded = 0;
    while (uploaded < maxUploads) {
        CompletedMesh cm;
        {
            std::lock_guard lock(m_completedMutex);
            if (m_completedMeshes.empty())
                break;
            cm = std::move(m_completedMeshes.front());
            m_completedMeshes.pop();
        }

        uint64_t key = ChunkKey(cm.meshData.chunkX, cm.meshData.chunkZ);
        m_pendingChunks.erase(key);

        LoadedChunk lc;
        lc.chunk = std::move(cm.chunk);
        lc.gpuData = renderer.CreateChunkBuffers(cm.meshData.vertices, cm.meshData.indices);
        if (!cm.foliageNear.indices.empty()) {
            lc.foliageNear = renderer.CreateChunkBuffers(cm.foliageNear.vertices,
                                                         cm.foliageNear.indices);
        }
        if (!cm.foliageFar.indices.empty()) {
            lc.foliageFar = renderer.CreateChunkBuffers(cm.foliageFar.vertices,
                                                        cm.foliageFar.indices);
        }
        m_loadedChunks[key] = std::move(lc);

        ++uploaded;
    }
}

void WorldManager::UnloadDistantChunks(int playerCX, int playerCZ) {
    int unloadDist = m_renderDistance + 2; // unload slightly beyond render distance
    int unloadDistSq = unloadDist * unloadDist;

    std::vector<uint64_t> toRemove;
    for (auto& [key, lc] : m_loadedChunks) {
        int cx = lc.chunk->GetChunkX();
        int cz = lc.chunk->GetChunkZ();
        int dx = cx - playerCX;
        int dz = cz - playerCZ;
        if (dx * dx + dz * dz > unloadDistSq) {
            toRemove.push_back(key);
        }
    }

    for (uint64_t key : toRemove) {
        m_loadedChunks.erase(key);
    }
}
