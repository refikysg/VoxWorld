#include "WorldManager.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

WorldManager::WorldManager(Renderer& renderer, int renderDistance)
    : m_renderer(renderer),
      m_edits(std::make_shared<EditMap>()),
      m_renderDistance(renderDistance)
{
    // Build the procedural foliage library before any worker touches it.
    Foliage::Initialize();
    m_terrain.Initialize(1337);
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
    float surfaceHeight = m_terrain.GetSurfaceHeight(pos.x, pos.z);
    m_renderer.SetUnderground(pos.y < surfaceHeight - 2.0f);
}

void WorldManager::Render(Renderer& renderer) {
    // Process completed meshes (GPU upload) - 8 uploads per frame for fast streaming
    // Uploads are cheap now (a chunk meshes in ~4 ms on a worker), so drain
    // far more per frame.  This is what stops visible gaps appearing when the
    // player glides quickly into fresh terrain.
    ProcessCompletedMeshes(renderer, 8);

    // Conservative culling: reject chunks well behind the camera.  A full
    // plane frustum test was tried but the matrix handed to DirectXMath's
    // BoundingFrustum rejected visible chunks; a dot-product test is safe and
    // still saves all geometry behind the player.
    const DirectX::XMFLOAT3 eye = renderer.GetCameraPosition();
    const DirectX::XMFLOAT3 fwd = renderer.GetCameraForward();

    // Foliage picks its detail level per chunk from the camera distance.
    // Both levels are already on the GPU, so this is only a sort of buffer
    // handles: no meshing, no allocation churn between frames.
    // Rebuild at most every 8 frames: the pass allocates two vectors and
    // copies every chunk handle, so doing it per frame was pure churn.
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

        // Snapshot the edit overlay once per job.  It is immutable after
        // publication, so the worker needs no lock; a later edit bumps the
        // version and the completed chunk is re-lit on the main thread.
        std::shared_ptr<const EditMap> edits;
        uint32_t editVersion = 0;
        {
            std::lock_guard lock(m_editMutex);
            edits = m_edits;
            editVersion = m_editVersion.load(std::memory_order_acquire);
        }

        m_threadPool.Submit([this, cx, cz, key, edits, editVersion]() {
            // Create chunk and generate terrain (runs on worker thread)
            auto chunk = std::make_unique<Chunk>(cx, cz);
            chunk->GenerateTerrain(m_terrain);

            // Re-apply persistent block edits, then light the chunk.  Both
            // use the same snapshot, so the mesh sees exactly the light it
            // was built against.
            chunk->ApplyEdits(*edits);
            chunk->ComputeLight(m_terrain, edits.get());

            // Build mesh (CPU-side vertex/index data)
            ChunkMeshData meshData = chunk->BuildMesh(m_terrain, edits.get());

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
                cm.editVersion    = editVersion;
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

        // An edit may have landed while this chunk was on a worker.  Re-run
        // its light and meshes on the main thread with the published overlay,
        // but only when the edit is close enough to matter.
        const std::shared_ptr<const EditMap> edits = CurrentEdits();
        if (cm.editVersion != m_editVersion.load(std::memory_order_acquire) &&
            EditsNearChunk(*edits, cm.meshData.chunkX, cm.meshData.chunkZ)) {
            cm.chunk->ApplyEdits(*edits);
            cm.chunk->ComputeLight(m_terrain, edits.get());
            cm.meshData    = cm.chunk->BuildMesh(m_terrain, edits.get());
            cm.foliageNear = cm.chunk->BuildFoliageMesh(Foliage::Detail::Near);
            cm.foliageFar  = cm.chunk->BuildFoliageMesh(Foliage::Detail::Far);
        }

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

// ---------------------------------------------------------------------------
// Block editing and light updates
// ---------------------------------------------------------------------------

BlockType WorldManager::GetBlockAt(int wx, int wy, int wz) const {
    if (wy < 0) return BlockType::Stone;            // solid bedrock
    if (wy >= CHUNK_SIZE_Y) return BlockType::Air;

    const int cx = TerrainGenerator::FloorDiv(wx, CHUNK_SIZE_X);
    const int cz = TerrainGenerator::FloorDiv(wz, CHUNK_SIZE_Z);
    auto it = m_loadedChunks.find(ChunkKey(cx, cz));
    if (it == m_loadedChunks.end()) return BlockType::Air;

    return it->second.chunk->GetBlock(wx - cx * CHUNK_SIZE_X, wy,
                                      wz - cz * CHUNK_SIZE_Z);
}

uint8_t WorldManager::GetPackedLightAt(int wx, int wy, int wz) const {
    if (wy < 0 || wy >= CHUNK_SIZE_Y) return 0;
    const int cx = TerrainGenerator::FloorDiv(wx, CHUNK_SIZE_X);
    const int cz = TerrainGenerator::FloorDiv(wz, CHUNK_SIZE_Z);
    auto it = m_loadedChunks.find(ChunkKey(cx, cz));
    if (it == m_loadedChunks.end()) return 0;
    return it->second.chunk->GetPackedLight(wx - cx * CHUNK_SIZE_X, wy,
                                            wz - cz * CHUNK_SIZE_Z);
}

// True when a solid prop (tree trunk/crown, bush, rock) occupies this cell.
// Props are not blocks, so this is a separate query over the owning chunk's
// placement list.  Ground cover (grass, flowers, plants) is deliberately
// excluded: it is knee-high scatter and must not block placement.
bool WorldManager::PropAt(int wx, int wy, int wz) const {
    const int cx = TerrainGenerator::FloorDiv(wx, CHUNK_SIZE_X);
    const int cz = TerrainGenerator::FloorDiv(wz, CHUNK_SIZE_Z);
    const uint64_t key = ChunkKey(cx, cz);
    auto it = m_loadedChunks.find(key);
    if (it == m_loadedChunks.end()) return false;

    const float fx = static_cast<float>(wx) + 0.5f;
    const float fy = static_cast<float>(wy) + 0.5f;
    const float fz = static_cast<float>(wz) + 0.5f;

    for (const auto& p : it->second.chunk->GetFoliage()) {
        if (!Foliage::IsSolidProp(p.model)) continue;

        int sx = 0, sz = 0, sy = 0;
        Foliage::GetFootprint(p.model, p.yaw, sx, sz, sy);
        const float voxel = Foliage::VoxelScale(p.model, Foliage::Detail::Near);

        const float minX = static_cast<float>(p.x);
        const float minZ = static_cast<float>(p.z);
        const float minY = static_cast<float>(p.y);
        const float maxX = minX + static_cast<float>(sx) * voxel;
        const float maxZ = minZ + static_cast<float>(sz) * voxel;
        const float maxY = minY + static_cast<float>(sy) * voxel;

        // The trunk column is solid; the crown is not, or you could never
        // build under a tree.  A margin keeps the trunk from reading as a
        // single hairline.
        const float margin = 0.30f + voxel * 2.0f;
        const float midX = (minX + maxX) * 0.5f;
        const float midZ = (minZ + maxZ) * 0.5f;
        if (fx >= midX - margin && fx <= midX + margin &&
            fz >= midZ - margin && fz <= midZ + margin &&
            fy >= minY && fy <= maxY)
            return true;
    }
    return false;
}

bool WorldManager::GetTarget(const Camera& camera, int reach, BlockPos& hit,
                             BlockPos& face, BlockType& type) const {
    if (!Raycast(camera, reach, hit, face)) return false;
    type = GetBlockAt(hit.x, hit.y, hit.z);
    return true;
}

std::shared_ptr<const EditMap> WorldManager::CurrentEdits() const {
    std::lock_guard lock(m_editMutex);
    return m_edits;
}

bool WorldManager::EditsNearChunk(const EditMap& edits, int cx, int cz) {
    // Light reaches 15 blocks and face culling reaches one block; a chunk
    // only needs a refresh if an edit lies within that margin.
    const int minX = cx * CHUNK_SIZE_X - 16;
    const int maxX = cx * CHUNK_SIZE_X + CHUNK_SIZE_X + 15;
    const int minZ = cz * CHUNK_SIZE_Z - 16;
    const int maxZ = cz * CHUNK_SIZE_Z + CHUNK_SIZE_Z + 15;

    for (const auto& [pos, type] : edits) {
        (void)type;
        if (pos.x >= minX && pos.x <= maxX &&
            pos.z >= minZ && pos.z <= maxZ)
            return true;
    }
    return false;
}

// Voxel traversal (Amanatides & Woo).  `hit` is the solid block the camera is
// looking at; `place` is the empty cell just before it, which is where a new
// block goes.
bool WorldManager::Raycast(const Camera& camera, int reach,
                           BlockPos& hit, BlockPos& place) const {
    const DirectX::XMFLOAT3 origin = camera.GetPosition();
    const DirectX::XMFLOAT3 dir    = camera.GetForwardVector();

    int x = static_cast<int>(std::floor(origin.x));
    int y = static_cast<int>(std::floor(origin.y));
    int z = static_cast<int>(std::floor(origin.z));

    const int stepX = dir.x >= 0.0f ? 1 : -1;
    const int stepY = dir.y >= 0.0f ? 1 : -1;
    const int stepZ = dir.z >= 0.0f ? 1 : -1;

    const float inf = std::numeric_limits<float>::infinity();
    const float tDeltaX = dir.x != 0.0f ? std::abs(1.0f / dir.x) : inf;
    const float tDeltaY = dir.y != 0.0f ? std::abs(1.0f / dir.y) : inf;
    const float tDeltaZ = dir.z != 0.0f ? std::abs(1.0f / dir.z) : inf;

    auto firstBoundary = [](float originF, int cell, int step, float delta) {
        if (delta == std::numeric_limits<float>::infinity()) return delta;
        return (step > 0 ? (cell + 1 - originF) : (originF - cell)) * delta;
    };
    float tMaxX = firstBoundary(origin.x, x, stepX, tDeltaX);
    float tMaxY = firstBoundary(origin.y, y, stepY, tDeltaY);
    float tMaxZ = firstBoundary(origin.z, z, stepZ, tDeltaZ);

    int lastX = x, lastY = y, lastZ = z;
    float t = 0.0f;

    while (t <= static_cast<float>(reach)) {
        if (GetBlockAt(x, y, z) != BlockType::Air) {
            hit = {x, y, z};
            place = {lastX, lastY, lastZ};
            return true;
        }

        // Solid props (trees, bushes, rocks) block the ray the same way a
        // block does: the ray stops at the cell the prop occupies and the
        // placement goes into the air cell just before it.
        if (PropAt(x, y, z)) {
            hit = {x, y, z};
            place = {lastX, lastY, lastZ};
            return true;
        }

        lastX = x;
        lastY = y;
        lastZ = z;

        if (tMaxX < tMaxY && tMaxX < tMaxZ) {
            x += stepX;
            t = tMaxX;
            tMaxX += tDeltaX;
        } else if (tMaxY < tMaxZ) {
            y += stepY;
            t = tMaxY;
            tMaxY += tDeltaY;
        } else {
            z += stepZ;
            t = tMaxZ;
            tMaxZ += tDeltaZ;
        }
    }
    return false;
}

void WorldManager::RelightChunk(LoadedChunk& lc, const EditMap& edits) {
    // A block change moves faces as well as light, so the terrain and foliage
    // meshes are always rebuilt, not only when the light checksum changed.
    lc.chunk->ComputeLight(m_terrain, &edits);

    ChunkMeshData mesh = lc.chunk->BuildMesh(m_terrain, &edits);
    lc.gpuData = m_renderer.CreateChunkBuffers(mesh.vertices, mesh.indices);

    ChunkMeshData foliageNear = lc.chunk->BuildFoliageMesh(Foliage::Detail::Near);
    ChunkMeshData foliageFar  = lc.chunk->BuildFoliageMesh(Foliage::Detail::Far);
    lc.foliageNear = m_renderer.CreateChunkBuffers(foliageNear.vertices,
                                                   foliageNear.indices);
    lc.foliageFar  = m_renderer.CreateChunkBuffers(foliageFar.vertices,
                                                   foliageFar.indices);
}

void WorldManager::RelightAround(int wx, int wy, int wz) {
    (void)wy;
    const std::shared_ptr<const EditMap> edits = CurrentEdits();

    // A level-15 source changes light within 15 blocks, which can touch up to
    // a 3x3 group of chunks.  Nothing outside that neighbourhood is visited.
    const int cx0 = TerrainGenerator::FloorDiv(wx - 15, CHUNK_SIZE_X);
    const int cx1 = TerrainGenerator::FloorDiv(wx + 15, CHUNK_SIZE_X);
    const int cz0 = TerrainGenerator::FloorDiv(wz - 15, CHUNK_SIZE_Z);
    const int cz1 = TerrainGenerator::FloorDiv(wz + 15, CHUNK_SIZE_Z);

    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            auto it = m_loadedChunks.find(ChunkKey(cx, cz));
            if (it != m_loadedChunks.end())
                RelightChunk(it->second, *edits);
        }
    }
}

bool WorldManager::EditBlock(int wx, int wy, int wz, BlockType type) {
    if (wy <= 0 || wy >= CHUNK_SIZE_Y) return false;

    const int cx = TerrainGenerator::FloorDiv(wx, CHUNK_SIZE_X);
    const int cz = TerrainGenerator::FloorDiv(wz, CHUNK_SIZE_Z);
    auto it = m_loadedChunks.find(ChunkKey(cx, cz));
    if (it == m_loadedChunks.end()) return false;

    Chunk& chunk = *it->second.chunk;
    const int lx = wx - cx * CHUNK_SIZE_X;
    const int lz = wz - cz * CHUNK_SIZE_Z;
    if (chunk.GetBlock(lx, wy, lz) == type) return false;

    // Publish the new overlay first: a chunk that finishes generating from
    // now on will see the edit, and a stale one is caught by the version
    // check in ProcessCompletedMeshes.
    {
        std::lock_guard lock(m_editMutex);
        auto next = std::make_shared<EditMap>(*m_edits);
        (*next)[BlockPos{wx, wy, wz}] = type;
        m_edits = std::move(next);
        m_editVersion.fetch_add(1, std::memory_order_release);
    }

    chunk.SetBlock(lx, wy, lz, type);
    chunk.RecomputeColumnHeight(lx, lz);

    RelightAround(wx, wy, wz);
    return true;
}

bool WorldManager::PlaceBlock(int wx, int wy, int wz, BlockType type) {
    if (type == BlockType::Air) return false;
    if (GetBlockAt(wx, wy, wz) != BlockType::Air) return false;
    return EditBlock(wx, wy, wz, type);
}

bool WorldManager::BreakBlock(int wx, int wy, int wz) {
    if (wy <= 0) return false;   // bedrock layer is not editable
    if (GetBlockAt(wx, wy, wz) == BlockType::Air) return false;
    return EditBlock(wx, wy, wz, BlockType::Air);
}

bool WorldManager::PlaceBlockAtCursor(const Camera& camera, BlockType type,
                                      int reach) {
    BlockPos hit, place;
    if (!Raycast(camera, reach, hit, place)) return false;
    (void)hit;
    return PlaceBlock(place.x, place.y, place.z, type);
}

bool WorldManager::BreakBlockAtCursor(const Camera& camera, int reach) {
    BlockPos hit, place;
    if (!Raycast(camera, reach, hit, place)) return false;
    (void)place;
    return BreakBlock(hit.x, hit.y, hit.z);
}
