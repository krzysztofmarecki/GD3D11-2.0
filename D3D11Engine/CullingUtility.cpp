#include "CullingUtility.h"
#include "OcclusionCulling.h"
#include "Octree.h"
#include "GothicAPI.h" // timing, do usuniecia kmarecki todo
#include "zCVob.h"
#include "zCVobLight.h"
#include "BaseGraphicsEngine.h"
#include "BaseLineRenderer.h"

template<OcclusionCulling::CameraType ct>
void RenderOccluders( OcclusionCulling& occlusionCulling, const float distanceMax, const __m128 camPos, const std::unique_ptr<Octree>& octree, bool mainCamera, RenderOccludersAllocationCache& allocationCache )
{
    allocationCache.clear();
    octree->GetNodesInFrustrum( occlusionCulling, allocationCache.frustrumCulledNodes );
    const float distanceMaxSquared = distanceMax * distanceMax;


    for ( const Octree* node : allocationCache.frustrumCulledNodes ) {
        const float distanceToCameraSquared = Toolbox::ComputePointAABBDistanceXZSquared( camPos, node->GetAABBMin(), node->GetAABBMax() );
        if ( distanceToCameraSquared > distanceMaxSquared )
            continue;
        if ( !occlusionCulling.IsInFrustum( node->GetAABBMin(), node->GetAABBMax() ) ) {

            __debugbreak();
            std::abort();
        }

        allocationCache.frustrumCulledNodeDistances.push_back( { node, distanceToCameraSquared } );
    }

    const float LodsDistances[WorldMeshBatch::LoD::COUNT] = {
        /*main camera*/ fminf( distanceMax, 3'000 ), fminf( distanceMax, 6'000 ), distanceMax,
        /*shadow map*/  /*fminf( distanceMax, 15'000 ),*/ distanceMax };
	float LodDistancesSquared[WorldMeshBatch::LoD::COUNT];
	for ( int i = 0; i < WorldMeshBatch::LoD::COUNT; i++ )
		LodDistancesSquared[i] = LodsDistances[i] * LodsDistances[i];

	

    if ( mainCamera ) {
        
        for ( const NodeDistance& nodeDistance : allocationCache.frustrumCulledNodeDistances ) {
            const Octree* node = nodeDistance.node;
            const std::vector<WorldMeshBatch>& worldMeshBatches = node->GetWorldMeshBatches( );
            for ( const WorldMeshBatch& worldMeshBatch : worldMeshBatches ) {
                const XMFLOAT2 distXZ_XYZ_Squared = ComputePointAABBDistanceSquaredpacked( camPos, worldMeshBatch.GetAABBMin(), worldMeshBatch.GetAABBMax() );

                int lod = -1;
                for ( int i = WorldMeshBatch::LoD::MainCameraLoD2; i >= WorldMeshBatch::LoD::MainCameraLoD0; i-- ) {
                    if ( distXZ_XYZ_Squared.x <= LodDistancesSquared[i] )
                        lod = i;
                }

                if ( lod != -1 ) {
                    if ( occlusionCulling.IsInFrustum( worldMeshBatch.GetAABBMin(lod), worldMeshBatch.GetAABBMax(lod) ) )
                        allocationCache.wmbPtrDist.push_back( { &worldMeshBatch, distXZ_XYZ_Squared.y, WorldMeshBatch::LoD(lod) } );
                }
            }
        }
    }
    else {
        for ( const NodeDistance& nodeDistance : allocationCache.frustrumCulledNodeDistances ) {
            const Octree* node = nodeDistance.node;
            for ( int lod = 0; lod < WorldMeshBatch::LoD::SHADOW_MAP_COUNT; lod++ ) {
                const std::vector<WorldMeshBatch>& worldMeshBatches = node->GetWorldMeshBatches( );
                for ( const WorldMeshBatch& worldMeshBatch : worldMeshBatches ) {
                    const XMFLOAT2 distXZ_XYZ_Squared = ComputePointAABBDistanceSquaredpacked( camPos, worldMeshBatch.GetAABBMin(), worldMeshBatch.GetAABBMax() );
                    
                    int lod = -1;
                    for ( int i = WorldMeshBatch::LoD::ShadowMapLoD0; i >= WorldMeshBatch::LoD::ShadowMapLoD0; i-- ) {
                        if ( distXZ_XYZ_Squared.x <= LodDistancesSquared[i] )
                            lod = i;
                    }
                    if ( lod != -1 ) {
                        if ( occlusionCulling.IsInFrustum( worldMeshBatch.GetAABBMin( lod ), worldMeshBatch.GetAABBMax( lod ) ) )
                            allocationCache.wmbPtrDist.push_back( { &worldMeshBatch, distXZ_XYZ_Squared.y, WorldMeshBatch::LoD(lod) } );
                    }
                }
            }
        }
    }
    
    std::sort( allocationCache.wmbPtrDist.begin(), allocationCache.wmbPtrDist.end(), []( const auto& lhs, const auto& rhs ) {
        return lhs.distance < rhs.distance;
        } );

    std::vector<float4> vbTransformed;
    vbTransformed.reserve( 2048 ); // kmarecki todo: get max size in batch

    for ( const WorldBatchPointerDistance& wmbPD : allocationCache.wmbPtrDist ) {
        // kmarecki todo: frustum culling 2x!
        if ( !occlusionCulling.IsVisible<ct>( wmbPD.wmb->GetAABBMin(wmbPD.lod), wmbPD.wmb->GetAABBMax(wmbPD.lod) ) ) {
            continue;
        }
        vbTransformed.reserve( wmbPD.wmb->GetVerticies(wmbPD.lod).size() );
        occlusionCulling.TransformVertices( wmbPD.wmb->GetVerticies(wmbPD.lod), vbTransformed ); // kmarecki todo: we could have specialized transform for perspective and ortho, but currently it's irrelevant
        
        occlusionCulling.RenderOccluders( vbTransformed, wmbPD.wmb->GetIndicies(wmbPD.lod), 0, wmbPD.wmb->GetIndicies(wmbPD.lod).size() / 3, !mainCamera );
    }
}
template void RenderOccluders<OcclusionCulling::CameraType::MainCamera>( OcclusionCulling& occlusionCulling, const float distanceMax, const __m128 camPos, const std::unique_ptr<Octree>& octree, bool mainCamera, RenderOccludersAllocationCache& allocationCache );
template void RenderOccluders<OcclusionCulling::CameraType::Sun>       ( OcclusionCulling& occlusionCulling, const float distanceMax, const __m128 camPos, const std::unique_ptr<Octree>& octree, bool mainCamera, RenderOccludersAllocationCache& allocationCache );

template<OcclusionCulling::CameraType ct>
int CollectVisibleVobs( const std::vector<const Octree*>& nodes, const OcclusionCulling& occlusionCulling, __m128 camPosForDistance, std::unordered_map< BaseVisualInfo*, std::vector<VobInstanceInfo>>& vobInstances )
{
    const float indoorVobDrawDistanceSquared       = powf( Engine::GAPI->GetRendererState().RendererSettings.IndoorVobDrawRadius,       2 );
    const float outdoorSmallVobDrawDistanceSquared = powf( Engine::GAPI->GetRendererState().RendererSettings.OutdoorSmallVobAndMobDrawRadius, 2 );
    const float outdoorBigVobDrawDistanceSquared   = powf( Engine::GAPI->GetRendererState().RendererSettings.OutdoorVobDrawRadius,      2 );
    int visibleVobs = 0;
    for ( const Octree* node : nodes ) {
        const float distSquared = Toolbox::ComputePointAABBDistanceSquared( camPosForDistance, node->GetAABBMin(), node->GetAABBMax() );

        if ( distSquared < indoorVobDrawDistanceSquared )
            CollectVisibleVobs<ct>( occlusionCulling, vobInstances, visibleVobs, node->GetIndoorVobs(), indoorVobDrawDistanceSquared, camPosForDistance );
        if ( distSquared < outdoorSmallVobDrawDistanceSquared )
            CollectVisibleVobs<ct>( occlusionCulling, vobInstances, visibleVobs, node->GetSmallVobs(), outdoorSmallVobDrawDistanceSquared, camPosForDistance );
        if ( distSquared < outdoorBigVobDrawDistanceSquared )
            CollectVisibleVobs<ct>( occlusionCulling, vobInstances, visibleVobs, node->GetBigVobs(), outdoorBigVobDrawDistanceSquared, camPosForDistance );
    }

    return visibleVobs;
}
template int CollectVisibleVobs<OcclusionCulling::CameraType::MainCamera>( const std::vector<const Octree*>& nodes, const OcclusionCulling& occlusionCulling, __m128 camPosForDistance, std::unordered_map< BaseVisualInfo*, std::vector<VobInstanceInfo>>& vobInstances );
template int CollectVisibleVobs<OcclusionCulling::CameraType::Sun>       ( const std::vector<const Octree*>& nodes, const OcclusionCulling& occlusionCulling, __m128 camPosForDistance, std::unordered_map< BaseVisualInfo*, std::vector<VobInstanceInfo>>& vobInstances );

template<OcclusionCulling::CameraType ct>
void CollectVisibleMobs( const std::vector<const Octree*>& nodes, const OcclusionCulling& occlusionCulling, __m128 camPosForDistance, std::vector<SkeletalVobInfo*>& mobs )
{
    const float mobDrawDistanceSquared = powf( Engine::GAPI->GetRendererState().RendererSettings.OutdoorSmallVobAndMobDrawRadius, 2 );
    for ( const Octree* node : nodes ) {
        const float distSquared = Toolbox::ComputePointAABBDistanceXZSquared( camPosForDistance, node->GetAABBMin(), node ->GetAABBMax());

        if ( distSquared < mobDrawDistanceSquared )
            CVVH_AddNotDrawnVobToList<ct>( occlusionCulling, mobs, node->GetMobs(), mobDrawDistanceSquared, camPosForDistance );
    }
}
template void CollectVisibleMobs<OcclusionCulling::CameraType::MainCamera>( const std::vector<const Octree*>& nodes, const OcclusionCulling& occlusionCulling, __m128 camPosForDistance, std::vector<SkeletalVobInfo*>& mobs );
template void CollectVisibleMobs<OcclusionCulling::CameraType::Sun>       ( const std::vector<const Octree*>& nodes, const OcclusionCulling& occlusionCulling, __m128 camPosForDistance, std::vector<SkeletalVobInfo*>& mobs );

XMFLOAT2 ComputePointAABBDistanceSquaredpacked( __m128 p, __m128 min, __m128 max )
{
    __m128 d = _mm_max_ps( _mm_max_ps( _mm_set_ps1( 0 ), _mm_sub_ps( min, p ) ), _mm_sub_ps( p, max ) );
    float distanceXZSquared = d.m128_f32[0] * d.m128_f32[0] + d.m128_f32[2] * d.m128_f32[2];
    float distaneXYZSquared = distanceXZSquared + d.m128_f32[1] * d.m128_f32[1];
    return XMFLOAT2( distanceXZSquared, distaneXYZSquared );
}

void CollectVisibleLights( const std::vector<const Octree*>& nodes, const OcclusionCulling& occlusionCulling, __m128 camPosForDistance, const __m128 playerPosForLightsDistance, std::vector<VobLightInfo*>& lights )
{
    const float lightsDrawDistanceSquared = powf( Engine::GAPI->GetRendererState().RendererSettings.VisualFXDrawRadius, 2 );
    for ( const Octree* node : nodes ) {
        const float distSquared = Toolbox::ComputePointAABBDistanceXZSquared( camPosForDistance, node->GetAABBMin(), node->GetAABBMax() );

        if ( distSquared < lightsDrawDistanceSquared ) {
            const float minDynamicUpdateLightRange = Engine::GAPI->GetRendererState().RendererSettings.MinLightShadowUpdateRange;

            for ( const VobLightBB& vliBB : node->GetLights() ) {
                VobLightInfo* vi = vliBB.light;

                if ( vi->Vob->IsEnabled() /*&& vi->Vob->GetShowVisual()*/ ) {
                    float distToLightSquared = Toolbox::ComputePointAABBDistanceSquared( camPosForDistance, vliBB.aabbMin, vliBB.aabbMax);
#ifndef NDEBUG

                    const zTBBox3D vobBBGothic = vi->Vob->GetBBox();
                    auto validate = [&]( float x, float y ) {
                        if ( x != y ) {
                            Engine::GraphicsEngine->GetLineRenderer()->AddAABBMinMax( vobBBGothic.Min, vobBBGothic.Max, XMFLOAT4( 1, 0, 0, 1 ) );
                            Engine::GraphicsEngine->GetLineRenderer()->AddAABBMinMax( XMFLOAT3( vliBB.aabbMin.m128_f32), XMFLOAT3( vliBB.aabbMax.m128_f32), XMFLOAT4( 0, 1, 0, 1 ) );
                            
                            LogError() << "x=" << x << "\ty=" << y << "\tdistance=" << distToLightSquared;

                            if ( distToLightSquared < 1000 ) {
                                LogError() << "blisko";
                            }

                        }
                    };
                    validate( vobBBGothic.Min.x, vliBB.aabbMin.m128_f32[0] );
                    validate( vobBBGothic.Min.y, vliBB.aabbMin.m128_f32[1] );
                    validate( vobBBGothic.Min.z, vliBB.aabbMin.m128_f32[2] );
                    validate( vobBBGothic.Max.x, vliBB.aabbMax.m128_f32[0] );
                    validate( vobBBGothic.Max.y, vliBB.aabbMax.m128_f32[1] );
                    validate( vobBBGothic.Max.z, vliBB.aabbMax.m128_f32[2] );
#endif // !NDEBUG
                    if ( distToLightSquared > lightsDrawDistanceSquared )
                        continue;

                    const bool isVisible = occlusionCulling.IsVisible<OcclusionCulling::CameraType::MainCamera>( vliBB.aabbMin, vliBB.aabbMax );

                    if ( !isVisible )
                        continue;

                    // Update the lights shadows if: Light is dynamic or full shadow-updates are set
                    if ( !vi->IsPFXVobLight ) {
                        if ( Engine::GAPI->GetRendererState().RendererSettings.EnablePointlightShadows >= GothicRendererSettings::PLS_FULL
                            || (Engine::GAPI->GetRendererState().RendererSettings.EnablePointlightShadows >= GothicRendererSettings::PLS_UPDATE_DYNAMIC && !vi->Vob->IsStatic()) ) {
                            // Now check for distances, etc
                            float lightPlayerDist;
                            XMStoreFloat( &lightPlayerDist, XMVector3Length( playerPosForLightsDistance - vi->Vob->GetPositionWorldXM() ) );
                            if ( vi->Vob->GetLightRange() > minDynamicUpdateLightRange && lightPlayerDist < vi->Vob->GetLightRange() * 1.5f )
                                vi->UpdateShadows = true;
                        }
                    }

                    lights.push_back( vi );
                }
            }
        }
    }
}

void CollectMobsIntersectingAABB( const std::vector<const Octree*>& nodes, const __m128 aabbMin, const __m128 aabbMax, std::vector<SkeletalVobInfo*>& mobs )
{
    for ( const Octree* node : nodes ) {
        for ( const auto& skeletalVobBB : node->GetMobs() ) {
            if ( Toolbox::AABBsOverlapping( skeletalVobBB.aabbMin, skeletalVobBB.aabbMax, aabbMin, aabbMax ) ) {
                mobs.push_back( skeletalVobBB.mob );
            }
        }
    }
}

// kmarecki todo: octree
extern std::unique_ptr<Octree> g_octree;
extern JobSystem g_jobSystem;
void JobRenderOccludersMainCameraAndKickRest( void* param )
{
    const auto timePointJobStart = std::chrono::high_resolution_clock::now();
    OcclusionCullingPayload* pPayload = reinterpret_cast<OcclusionCullingPayload*>(param);
    pPayload->pTimings->DelayKickOccluderRenderMainCameraMs = TimerMs::ElapsedTime( pPayload->timePointKickTime, timePointJobStart );
    {
        TimerMs timer( pPayload->pTimings->OccluderRenderMainCameraMs );
        RenderOccluders<OcclusionCulling::CameraType::MainCamera>( *(pPayload->pOcclusionCulling), pPayload->occluderRange, pPayload->viewCameraPosition, g_octree, true, *(pPayload->pRenderOccludersAllocationCache) );
    }

    pPayload->pCullingMetadata->clear();
    pPayload->pCollectVisibleVobsAllocationCache->clear();
    g_octree->GetNodesVisible<OcclusionCulling::CameraType::MainCamera>( *(pPayload->pOcclusionCulling), pPayload->pCollectVisibleVobsAllocationCache->visibleNodes );


    {
        JobSystem::Declaration declVobs;
        declVobs.m_param = reinterpret_cast<void*>(pPayload);
        declVobs.m_pCounter = pPayload->pCounterCollectVobs;
        declVobs.m_pEntryPoint = JobCollectVobsMainCamera;
        declVobs.m_priority = JobSystem::Priority::HIGH;
        //JobCollectVobsMainCamera( declVobs.m_param );
        g_jobSystem.KickJob( declVobs );
    }
    {
        JobSystem::Declaration declMobs;
        declMobs.m_param = reinterpret_cast<void*>(pPayload);
        declMobs.m_pCounter = pPayload->pCounterCollectMobs;
        declMobs.m_pEntryPoint = JobCollectMobsMainCamera;
        declMobs.m_priority = JobSystem::Priority::HIGH;
        //JobCollectMobsMainCamera( declMobs.m_param );
        g_jobSystem.KickJob( declMobs );
    }
    {
        JobSystem::Declaration declLights;
        declLights.m_param = reinterpret_cast<void*>(pPayload);
        declLights.m_pCounter = pPayload->pCounterCollectLights;
        declLights.m_pEntryPoint = JobCollectLights;
        declLights.m_priority = JobSystem::Priority::HIGH;
        //JobCollectLights( declLights.m_param );
        g_jobSystem.KickJob( declLights );
    }

    pPayload->timePointJobFinish = std::chrono::high_resolution_clock::now();
}

void JobCollectVobsMainCamera( void* param )
{
    OcclusionCullingPayload* pPayload = reinterpret_cast<OcclusionCullingPayload*>(param);
    TimerMs timer( pPayload->pTimings->CollectVisibleVobsMainCameraMs );
    pPayload->pCullingMetadata->vobsNum = CollectVisibleVobs<OcclusionCulling::CameraType::MainCamera>( pPayload->pCollectVisibleVobsAllocationCache->visibleNodes, *(pPayload->pOcclusionCulling), pPayload->mainCameraPosition, pPayload->pCullingMetadata->vobInstances );
}

void JobCollectMobsMainCamera( void* param )
{
    OcclusionCullingPayload* pPayload = reinterpret_cast<OcclusionCullingPayload*>(param);
    TimerMs timer( pPayload->pTimings->CollectVisibleMobsMainCameraMs );
    CollectVisibleMobs< OcclusionCulling::CameraType::MainCamera>( pPayload->pCollectVisibleVobsAllocationCache->visibleNodes, *(pPayload->pOcclusionCulling), pPayload->mainCameraPosition, pPayload->pCullingMetadata->mobs );
}

void JobCollectLights( void* param )
{
    OcclusionCullingPayload* pPayload = reinterpret_cast<OcclusionCullingPayload*>(param);
    TimerMs timer( pPayload->pTimings->CollectVisibleLightsMs );
    CollectVisibleLights( pPayload->pCollectVisibleVobsAllocationCache->visibleNodes, *(pPayload->pOcclusionCulling), pPayload->mainCameraPosition, pPayload->playerPosition, pPayload->pCullingMetadata->lights );
}

void JobRenderOccludersShadowAndKickRest( void* param ) {
    const auto timePointJobStart = std::chrono::high_resolution_clock::now();
    OcclusionCullingPayload* pPayload = reinterpret_cast<OcclusionCullingPayload*>(param);
    pPayload->pTimings->DelayKickOccluderRenderShadowMapMs = TimerMs::ElapsedTime( pPayload->timePointKickTime, timePointJobStart );
    {
        TimerMs timer( Engine::GAPI->GetTimings().OccluderRenderShadowMapMs );
        RenderOccluders<OcclusionCulling::CameraType::Sun>( *(pPayload->pOcclusionCulling), pPayload->occluderRange, pPayload->viewCameraPosition, g_octree, false, *pPayload->pRenderOccludersAllocationCache);
    }

    pPayload->pCullingMetadata->clear();
    pPayload->pCollectVisibleVobsAllocationCache->clear();

    g_octree->GetNodesVisible<OcclusionCulling::CameraType::Sun>( *(pPayload->pOcclusionCulling), pPayload->pCollectVisibleVobsAllocationCache->visibleNodes);

    {
        JobSystem::Declaration declVobs;
        declVobs.m_param = reinterpret_cast<void*>(pPayload);
        declVobs.m_pCounter = pPayload->pCounterCollectVobs;
        declVobs.m_pEntryPoint = JobCollectVobsShadow;
        declVobs.m_priority = JobSystem::Priority::LOW;
        //JobCollectVobsShadow( declVobs.m_param );
        g_jobSystem.KickJob( declVobs );
    }

    {
        JobSystem::Declaration declMobs;
        declMobs.m_param = reinterpret_cast<void*>(pPayload);
        declMobs.m_pCounter = pPayload->pCounterCollectMobs;
        declMobs.m_pEntryPoint = JobCollectMobsShadow;
        declMobs.m_priority = JobSystem::Priority::LOW;
        //JobCollectMobsShadow( declMobs.m_param );
        g_jobSystem.KickJob( declMobs );
    }
}

void JobCollectVobsShadow( void* param )
{
    OcclusionCullingPayload* pPayload = reinterpret_cast<OcclusionCullingPayload*>(param);

    TimerMs timer( Engine::GAPI->GetTimings().CollectVisibleVobsShadowMapMs );
    pPayload->pCullingMetadata->vobsNum = CollectVisibleVobs<OcclusionCulling::CameraType::Sun>( pPayload->pCollectVisibleVobsAllocationCache->visibleNodes, *(pPayload->pOcclusionCulling), pPayload->mainCameraPosition, pPayload->pCullingMetadata->vobInstances );
}

void JobCollectMobsShadow( void* param )
{
    OcclusionCullingPayload* pPayload = reinterpret_cast<OcclusionCullingPayload*>(param);
    TimerMs time( Engine::GAPI->GetTimings().CollectVisibleMobsShadowMapMs );
    CollectVisibleMobs<OcclusionCulling::CameraType::Sun>( pPayload->pCollectVisibleVobsAllocationCache->visibleNodes, *(pPayload->pOcclusionCulling), pPayload->mainCameraPosition, pPayload->pCullingMetadata->mobs );
}


template<OcclusionCulling::CameraType ct>
void CollectVisibleVobs( const OcclusionCulling& occlusionCulling, std::unordered_map<BaseVisualInfo*, std::vector<VobInstanceInfo>>& vobInstances, int& vobsNum, const std::vector<VobBB>& source, float distSquaredMax, __m128 camPosForDistance )
{
    std::vector<VobInfo*> remVobs;

    for ( unsigned i = 0; i < source.size(); i++) {
        const VobBB& vobBB = source[i];
        const VobInfo* vobInfo = vobBB.vob;

        const float distSquared = Toolbox::ComputePointAABBDistanceSquared( camPosForDistance, vobBB.aabbMin, vobBB.aabbMax );
#ifndef NDEBUG
        const __m128 vobAABBMinCached = vobBB.aabbMin;
        const __m128 vobAABBMaxCached = vobBB.aabbMax;
        const zTBBox3D vobBBGothic = vobInfo->Vob->GetBBox();
        auto validate = [i, vobInfo, distSquared, vobBBGothic, vobBB]( float x, float y ) {
            if ( x != y) {
                Engine::GraphicsEngine->GetLineRenderer()->AddAABBMinMax( vobBBGothic.Min, vobBBGothic.Max, XMFLOAT4( 1, 0, 0, 1 ) );
                Engine::GraphicsEngine->GetLineRenderer()->AddAABBMinMax( XMFLOAT3( vobBB.aabbMin.m128_f32 ), XMFLOAT3( vobBB.aabbMax.m128_f32 ), XMFLOAT4( 0, 1, 0, 1 ) );
                LogError() << "x=" << x << "\ty=" << y << "\ti=" << i;
                if ( distSquared < 1000 ) {
                    LogError() << "blisko";
                }
            }
        };
        
        validate( vobBBGothic.Min.x , vobAABBMinCached.m128_f32[0] );
        validate( vobBBGothic.Min.y , vobAABBMinCached.m128_f32[1] );
        validate( vobBBGothic.Min.z , vobAABBMinCached.m128_f32[2] );
        validate( vobBBGothic.Max.x , vobAABBMaxCached.m128_f32[0] );
        validate( vobBBGothic.Max.y , vobAABBMaxCached.m128_f32[1] );
        validate( vobBBGothic.Max.z , vobAABBMaxCached.m128_f32[2] );
#endif // !NDEBUG

#if !defined(BUILD_SPACER_NET) && !defined(BUILD_SPACER)
        const bool showVisual = zCVob::GetShowMainVisual( *vobBB.pVobFlag );
#else
        const bool showVisual = vobInfo->Vob->GetShowVisual();
#endif // !defined(BUILD_SPACER_NET) && !defined(BUILD_SPACER)

        if ( (distSquared < distSquaredMax) && showVisual) {
            const bool isVisible = occlusionCulling.IsVisible<ct>( vobBB.aabbMin, vobBB.aabbMax );
            if ( isVisible ) {
                VobInstanceInfo vii;
                vii.world = vobInfo->WorldMatrix;
                vii.color = vobInfo->GroundColor;

                vobInstances[vobInfo->VisualInfo].push_back( vii );
                vobsNum++;
            }
        }
    }
}

template<OcclusionCulling::CameraType ct>
void CVVH_AddNotDrawnVobToList( const OcclusionCulling& occlusionCulling, std::vector<SkeletalVobInfo*>& target, const std::vector<SkeletalVobBB>& source, float distSquaredMax, __m128 camPosForDistance )
{
    for ( const SkeletalVobBB& svBB : source ) {
        SkeletalVobInfo* svi = svBB.mob;
#ifndef NDEBUG
        const zTBBox3D vobBBGothic = svi->Vob->GetBBox();
        auto validate = [=]( float x, float y ) {
            if ( x != y ) {
                Engine::GraphicsEngine->GetLineRenderer()->AddAABBMinMax( vobBBGothic.Min, vobBBGothic.Max, XMFLOAT4( 1, 0, 0, 1 ) );
                Engine::GraphicsEngine->GetLineRenderer()->AddAABBMinMax( XMFLOAT3( svBB.aabbMin.m128_f32 ), XMFLOAT3( svBB.aabbMax.m128_f32 ), XMFLOAT4( 0, 1, 0, 1 ) );
                LogError() << "x=" << x << "\ty=" << y;
            }
        };
        validate( vobBBGothic.Min.x, svBB.aabbMin.m128_f32[0] );
        validate( vobBBGothic.Min.y, svBB.aabbMin.m128_f32[1] );
        validate( vobBBGothic.Min.z, svBB.aabbMin.m128_f32[2] );
        validate( vobBBGothic.Max.x, svBB.aabbMax.m128_f32[0] );
        validate( vobBBGothic.Max.y, svBB.aabbMax.m128_f32[1] );
        validate( vobBBGothic.Max.z, svBB.aabbMax.m128_f32[2] );
#endif // !NDEBUG
        const float distSquared = Toolbox::ComputePointAABBDistanceSquared( camPosForDistance, svBB.aabbMin, svBB.aabbMax);
        if ( distSquared < distSquaredMax && svi->Vob->GetShowVisual() ) {
            if ( occlusionCulling.IsVisible<ct>( svBB.aabbMin, svBB.aabbMax ) ) {
                target.push_back( svi );
            }
        }
    }
}
template void CVVH_AddNotDrawnVobToList<OcclusionCulling::CameraType::MainCamera>( const OcclusionCulling& occlusionCulling, std::vector<SkeletalVobInfo*>& target, const std::vector<SkeletalVobBB>& source, float distSquaredMax, __m128 camPosForDistance );
template void CVVH_AddNotDrawnVobToList<OcclusionCulling::CameraType::Sun>       ( const OcclusionCulling& occlusionCulling, std::vector<SkeletalVobInfo*>& target, const std::vector<SkeletalVobBB>& source, float distSquaredMax, __m128 camPosForDistance );


TimerMs::TimerMs(float* output) : output(output), start( std::chrono::high_resolution_clock::now() ) { }

TimerMs::~TimerMs()
{
    if ( output ) {
        if (add)
            *output += ElapsedTime();
        else
            *output = ElapsedTime();

    }
}

float TimerMs::ElapsedTime() const
{
    auto stop = std::chrono::high_resolution_clock::now();
    return ElapsedTime( start, stop );
}

float TimerMs::ElapsedTime( TimePoint_t start, TimePoint_t stop )
{
    auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(stop - start);
    return duration.count() * 0.000001;
}
