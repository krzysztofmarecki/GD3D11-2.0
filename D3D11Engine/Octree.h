#pragma once
#include <immintrin.h>
//#include <cfloat>           // FLT_MAX
#include <memory>           // std::unique_ptr
#include "zTypes.h"         // zTBBox3D
#include "WorldObjects.h"   // VobInfo
#include "OcclusionCulling.h" // OcclusionCulling::CameraType

class Frustum;
class OcclusionCulling;

class Octree
{
    __m128 nodeAABBMin;
    __m128 nodeAABBMax;
    __m128 childAABBMin[8];
    __m128 childAABBMax[8];
    std::unique_ptr<Octree> children[8] = {};

    // if something doesn't entirely fit in child, it's there (no repetitions in tree (assuming that Add wasn't called multiple times on same vob))
    std::vector<VobBB> indoorVobs;
    std::vector<VobBB> smallVobs;
    std::vector<VobBB> bigVobs;
    std::vector<SkeletalVobBB> mobs;
    std::vector<VobLightBB> lights;
    std::vector<WorldMeshBatch> worldMeshBatches;
    std::vector<WorldMeshInfoMaterialInfo> worldMeshes;
    std::vector<WorldMeshInfoMaterialInfoCompact> worldMeshesCompact; // kmarecki: geting rid of old MeshInfo with CPU copy of VB and IB required more refactors, so WorldMeshInfoMaterialInfoCompact ended up being not used
                                                                      // will come back here later

    void PopulateOctree(__m128 aabbMin, __m128 aabbMax, int numLayers );
    void PopulateChildrenAABB( __m128 aabbMin, __m128 aabbMax );
    void GetNumVobsAtEachLevelInner( std::vector<int>& vecCache, int level = 0 );
    int GetChildIndexThatVobFitsIn( const zCVob* vob ) const;
    int GetChildIndexThatVobFitsIn( __m128 minAABB, __m128 maxAABB ) const;

    void GetStatistics( int& indoorVobsSize, int& smallVobsSize, int& bigVobsSize, int& mobsSize, int& lightsSize, int& wmbSize, int& wmiSize) const;

    template<class T>
    void FastRemove( std::vector<T>& vec, int i );
public:
    Octree( zTBBox3D bb, int numLayers );
    Octree( __m128 aabbMin, __m128 aabbMax, int numLayers );

    void Add( VobInfo* vobInfo );
    void Add( SkeletalVobInfo* skeletalVobInfo );
    void Add( VobLightInfo* vobLightInfo );
    void Add( WorldMeshBatch worldMeshBatch );
    void Add( const WorldMeshInfoMaterialInfo worldMeshInfoMaterialInfo );
    void Add( WorldMeshInfoMaterialInfoCompact&& worldMeshInfoMaterialInfoCompact );
    void Remove( const VobInfo* vobInfo );
    void Remove( const SkeletalVobInfo* skeletalVobInfo );
    void Remove( const VobLightInfo* vobLightInfo );
    void PrintStatistics() const;

    void GetNodesInFrustrum( const OcclusionCulling& occlusionCulling, std::vector<const Octree*>& visibleNodesCache ) const;
    template<OcclusionCulling::CameraType ct>
    void GetNodesVisible( const OcclusionCulling& occlusionCulling, std::vector<const Octree*>& visibleNodesCache ) const;
    void GetNodesIntersectingAABB( __m128 aabbMin, __m128 aabbMax, std::vector<const Octree*>& nodesIntersectingCache ) const;

    void GetNumVobsAtEachLevel( std::vector<int>& vecCache );
    
    const std::vector<VobBB>& GetIndoorVobs() const { return indoorVobs; }
    const std::vector<VobBB>& GetSmallVobs() const { return smallVobs; }
    const std::vector<VobBB>& GetBigVobs() const { return bigVobs; }
    const std::vector<SkeletalVobBB>& GetMobs() const { return mobs; }
    const std::vector<VobLightBB>& GetLights() const { return lights; }
    const std::vector<WorldMeshBatch>& GetWorldMeshBatches() const { return worldMeshBatches; }
    const std::vector<WorldMeshInfoMaterialInfo>& GetWorldMeshes() const { return worldMeshes; }
    const std::vector<WorldMeshInfoMaterialInfoCompact>& GetWorldMeshesCompact() const { return worldMeshesCompact; }

    const __m128 GetAABBMin() const { return nodeAABBMin; }
    const __m128 GetAABBMax() const { return nodeAABBMax; }

    // kmarecki todo: check for uniqueness 

    // kmarecki todo: check NaNs when adding vobs
   
};

