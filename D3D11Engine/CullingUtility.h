#pragma once
#include <vector>
#include "OcclusionCulling.h"
#include "WorldObjects.h"
#include "JobSystem/JobSystem.h"

class Octree;
//class WorldMeshBatch;
struct NodeDistance {
    const Octree* node;
    float distanceToCameraSquared = 0;
};
struct WorldBatchPointerDistance {
    const WorldMeshBatch* wmb;
    float distance;
    WorldMeshBatch::LoD lod;
};

struct TimerMs {
    using TimePoint_t = std::chrono::time_point<std::chrono::high_resolution_clock>;
    TimerMs( float* output );
    TimerMs( float& output ) : TimerMs( &output ) {};
    TimerMs( float& output, bool add ) : TimerMs( &output ) { this->add = add; };
    TimerMs() : TimerMs( nullptr ) {};
    ~TimerMs();

    float ElapsedTime() const;
    static float ElapsedTime( TimePoint_t start, TimePoint_t stop );
private:
    float* output;
    bool add = false;
    TimePoint_t start;
};

// this only exist, because I haven't written frame allocator yet
struct alignas(64) RenderOccludersAllocationCache {

    std::vector<const Octree*> frustrumCulledNodes;
    std::vector<NodeDistance> frustrumCulledNodeDistances;
    std::vector<WorldBatchPointerDistance> wmbPtrDist;

    void clear() {
        frustrumCulledNodes.clear();
        frustrumCulledNodeDistances.clear();
        wmbPtrDist.clear();
    }
};

// this only exist, because I haven't written frame allocator yet
struct alignas(64) CollectVisibleVobsAllocationCache {
    std::vector<const Octree*> visibleNodes;

    void clear() {
        visibleNodes.clear();
    }
};


struct alignas(64) CullingMetadata {
    std::vector<VobLightInfo*> lights;
    std::vector<SkeletalVobInfo*> mobs;
    std::vector<const MeshInfo*> worldMeshes;

    std::unordered_map< BaseVisualInfo*, std::vector<VobInstanceInfo>> vobInstances;
    std::unordered_map< BaseVisualInfo*, int > vobStartLocation; // kmarecki todo: not needed, but more to have convenient here for now, without frame allocator

    int vobsNum;
    // this exists only because I haven't written frame allocator yet
    void clear() {
        lights.clear();
        mobs.clear();
        worldMeshes.clear();

        vobInstances.clear();
        vobStartLocation.clear();

        vobsNum = 0;
    }
};

XMFLOAT2 ComputePointAABBDistanceSquaredpacked( __m128 p, __m128 min, __m128 max );

template<OcclusionCulling::CameraType ct>
void RenderOccluders( OcclusionCulling& occlusionCulling, const float distanceMax, const __m128 camPos, const std::unique_ptr<Octree>& octree, bool mainCamera, RenderOccludersAllocationCache& allocationCache );

template<OcclusionCulling::CameraType ct>
int CollectVisibleVobs( const std::vector<const Octree*>& nodes, const OcclusionCulling& occlusionCulling, __m128 camPosForDistance, std::unordered_map< BaseVisualInfo*, std::vector<VobInstanceInfo>>& vobInstances );

template<OcclusionCulling::CameraType ct>
void CollectVisibleMobs( const std::vector<const Octree*>& nodes, const OcclusionCulling& occlusionCulling, __m128 camPosForDistance, std::vector<SkeletalVobInfo*>& mobs );

void CollectVisibleLights( const std::vector<const Octree*>& nodes, const OcclusionCulling& occlusionCulling, __m128 camPosForDistance, const __m128 playerPosForLightsDistance, std::vector<VobLightInfo*>& lights );

void CollectMobsIntersectingAABB( const std::vector<const Octree*>& nodes, const __m128 aabbMin, const __m128 aabbMax, std::vector<SkeletalVobInfo*>& mobs );


template <OcclusionCulling::CameraType ct>
void CollectVisibleVobs( const OcclusionCulling& occlusionCulling, std::unordered_map< BaseVisualInfo*, std::vector<VobInstanceInfo>>& vobInstances, int& vobsNum, const std::vector<VobBB>& source, float distSquaredMax, __m128 camPosForDistance );


template <OcclusionCulling::CameraType ct>
void CVVH_AddNotDrawnVobToList( const OcclusionCulling& occlusionCulling, std::vector<SkeletalVobInfo*>& target, const std::vector<SkeletalVobBB>& source, float distSquaredMax, __m128 camPosForDistance );

struct OcclusionCullingPayload {
    OcclusionCulling*  pOcclusionCulling;
    RenderOccludersAllocationCache* pRenderOccludersAllocationCache;
    CollectVisibleVobsAllocationCache* pCollectVisibleVobsAllocationCache;
    CullingMetadata* pCullingMetadata;
    GothicRendererTiming* pTimings;
    JobSystem::Counter* pCounterRender;
    JobSystem::Counter* pCounterCollectVobs;
    JobSystem::Counter* pCounterCollectMobs;
    JobSystem::Counter* pCounterCollectLights;
    __m128 mainCameraPosition;
    __m128 viewCameraPosition;
    __m128 playerPosition;
    float occluderRange;
    std::chrono::time_point<std::chrono::high_resolution_clock> timePointKickTime;
    std::chrono::time_point<std::chrono::high_resolution_clock> timePointJobFinish;
};

void JobRenderOccludersMainCameraAndKickRest( void* param );
void JobCollectVobsMainCamera( void* param );
void JobCollectMobsMainCamera( void* param );
void JobCollectLights( void* param );

void JobRenderOccludersShadowAndKickRest( void* param );
void JobCollectVobsShadow( void* param );
void JobCollectMobsShadow( void* param );
