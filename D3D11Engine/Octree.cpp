#include "Octree.h"
#include "zCVob.h"
#include "zCCamera.h"
#include "OcclusionCulling.h"
#include "zCVobLight.h"

const float DEFAULT_W_VALUE = 0;

void Octree::PopulateOctree( __m128 aabbMin, __m128 aabbMax, int numLayers )
{
    nodeAABBMin = aabbMin;
    nodeAABBMax = aabbMax;
    // invalid values
    for ( int i = 0; i < 8; i++ ) {
        childAABBMin[i] = _mm_set_ps1( FLT_MAX);
        childAABBMax[i] = _mm_set_ps1(-FLT_MAX);
    }

    if ( numLayers == 0 ) return;
    
    PopulateChildrenAABB( aabbMin, aabbMax );
    for ( int i = 0; i < 8; i++ ) {
        children[i] = std::make_unique<Octree>( childAABBMin[i], childAABBMax[i], numLayers - 1 );
    }
}

void Octree::PopulateChildrenAABB( __m128 aabbMin, __m128 aabbMax )
{
    // kmarecki:
    // this is only for my sanity when I wrote this
    // I don't use any spatial relations beside parent-child
    // 
    // left handed, so greater Z is "background"
    // 
    //     TLB-------TRB
    //     | \       |\
    //     |  \      | \
    //     |    TLF--|--TRF
    //     BLB -|----BRB |
    //      \   |     \  |
    //       \  |      \ |
    //        BLF-------BRF
    enum ChildrenIndex {
        TLB = 0, // top left background
        TRB = 1,
        TLF = 2,
        TRF = 3,
        BLB = 4,
        BRB = 5,
        BLF = 6,
        BRF = 7, // bottom right foreground
    };

    __m128 aaBBMid = _mm_add_ps(_mm_mul_ps(_mm_set_ps1(0.5), aabbMin),
                                _mm_mul_ps(_mm_set_ps1(0.5), aabbMax));

    childAABBMin[TLB] = _mm_set_ps( 1, aaBBMid.m128_f32[2], aaBBMid.m128_f32[1], aabbMin.m128_f32[0] );
    childAABBMax[TLB] = _mm_set_ps( 1, aabbMax.m128_f32[2], aabbMax.m128_f32[1], aaBBMid.m128_f32[0] );

    childAABBMin[TRB] = _mm_set_ps( 1, aaBBMid.m128_f32[2], aaBBMid.m128_f32[1], aaBBMid.m128_f32[0] ); // aaBBMid
    childAABBMax[TRB] = _mm_set_ps( 1, aabbMax.m128_f32[2], aabbMax.m128_f32[1], aabbMax.m128_f32[0] ); // aabbMax

    childAABBMin[TLF] = _mm_set_ps( 1, aabbMin.m128_f32[2], aaBBMid.m128_f32[1], aabbMin.m128_f32[0] );
    childAABBMax[TLF] = _mm_set_ps( 1, aaBBMid.m128_f32[2], aabbMax.m128_f32[1], aaBBMid.m128_f32[0] );

    childAABBMin[TRF] = _mm_set_ps( 1, aabbMin.m128_f32[2], aaBBMid.m128_f32[1], aaBBMid.m128_f32[0] );
    childAABBMax[TRF] = _mm_set_ps( 1, aaBBMid.m128_f32[2], aabbMax.m128_f32[1], aabbMax.m128_f32[0] );


    childAABBMin[BLB] = _mm_set_ps( 1, aaBBMid.m128_f32[2], aabbMin.m128_f32[1], aabbMin.m128_f32[0] );
    childAABBMax[BLB] = _mm_set_ps( 1, aabbMax.m128_f32[2], aaBBMid.m128_f32[1], aaBBMid.m128_f32[0] );

    childAABBMin[BRB] = _mm_set_ps( 1, aaBBMid.m128_f32[2], aabbMin.m128_f32[1], aaBBMid.m128_f32[0] );
    childAABBMax[BRB] = _mm_set_ps( 1, aabbMax.m128_f32[2], aaBBMid.m128_f32[1], aabbMax.m128_f32[0] );

    childAABBMin[BLF] = _mm_set_ps( 1, aabbMin.m128_f32[2], aabbMin.m128_f32[1], aabbMin.m128_f32[0] ); // aabbMin
    childAABBMax[BLF] = _mm_set_ps( 1, aaBBMid.m128_f32[2], aaBBMid.m128_f32[1], aaBBMid.m128_f32[0] ); // aaBBMid

    childAABBMin[BRF] = _mm_set_ps( 1, aabbMin.m128_f32[2], aabbMin.m128_f32[1], aaBBMid.m128_f32[0] );
    childAABBMax[BRF] = _mm_set_ps( 1, aaBBMid.m128_f32[2], aaBBMid.m128_f32[1], aabbMax.m128_f32[0] );

}

void Octree::GetNumVobsAtEachLevelInner( std::vector<int>& vecCache, int level )
{
    vecCache[level] += smallVobs.size();
    vecCache[level] += bigVobs.size();
    if ( children[0] ) {
        for ( int i = 0; i < 8; i++ ) {
            children[i]->GetNumVobsAtEachLevelInner( vecCache, level + 1 );
        }

    }
}

Octree::Octree( zTBBox3D bb, int numLayers )
{
    __m128 aabbMin = _mm_set_ps( 1, bb.Min.z, bb.Min.y, bb.Min.x );
    __m128 aabbMax = _mm_set_ps( 1, bb.Max.z, bb.Max.y, bb.Max.x );

    PopulateOctree( aabbMin, aabbMax, numLayers );
}

Octree::Octree( __m128 aabbMin, __m128 aabbMax, int numLayers )
{
    PopulateOctree( aabbMin, aabbMax, numLayers );
}


int Octree::GetChildIndexThatVobFitsIn( const zCVob* vob ) const
{
    const zTBBox3D bb = vob->GetBBox();
    __m128 minAABB = _mm_set_ps( 1, bb.Min.z, bb.Min.y, bb.Min.x );
    __m128 maxAABB = _mm_set_ps( 1, bb.Max.z, bb.Max.y, bb.Max.x );
    return GetChildIndexThatVobFitsIn( minAABB, maxAABB );
}

int Octree::GetChildIndexThatVobFitsIn( __m128 minAABB, __m128 maxAABB ) const
{
    int indexOfChild = -1;
    // kmarecki todo: MSVC don't unroll
    for ( int i = 0; i < 8; i++ ) {
        __m128 minFitInChild = _mm_cmpge_ps( minAABB, childAABBMin[i] ); // equal in order to pass at w
        __m128 maxFitInChild = _mm_cmple_ps( maxAABB, childAABBMax[i] ); // equal in order to pass at w

        __m128 maskFitInChild = _mm_and_ps( minFitInChild, maxFitInChild );

        // it's CMOV
        if ( (_mm_movemask_ps( maskFitInChild ) == 0xF) ) {
            indexOfChild = i;
        }
    }
    return indexOfChild;
}

void Octree::GetStatistics( int& indoorVobsSize, int& smallVobsSize, int& bigVobsSize, int& mobsSize, int& lightsSize, int& wmbSize, int& wmiSize ) const
{
    indoorVobsSize  += indoorVobs.size();
    smallVobsSize   += smallVobs.size();
    bigVobsSize     += bigVobs.size();
    mobsSize        += mobs.size();
    lightsSize      += lights.size();
    wmbSize         += worldMeshBatches.size();
    wmiSize         += worldMeshes.size();

    for ( int i = 0; i < 8; i++ ) {
        if ( children[i] ) {
            children[i]->GetStatistics( indoorVobsSize, smallVobsSize, bigVobsSize, mobsSize, lightsSize, wmbSize, wmiSize);
        }
    }
}

void Octree::Add( VobInfo* vobInfo)
{
    const int indexOfChild = GetChildIndexThatVobFitsIn( vobInfo->Vob );

    if ( indexOfChild == -1 ) {
        // either don't fit in any, or we are at leaf
        // this mean that objects outside of Octree's main BB will end up in top node
        // could add here check if AABB are valid to check if we are at leaf and return true, or don't add and return false 

        if ( vobInfo->node )
            __debugbreak();
        assert( vobInfo->node == nullptr );
        vobInfo->node = this;
        const zTBBox3D bb = vobInfo->Vob->GetBBox();
        const __m128 min = _mm_set_ps( 1, bb.Min.z, bb.Min.y, bb.Min.x );
        const __m128 max = _mm_set_ps( 1, bb.Max.z, bb.Max.y, bb.Max.x );
#if !defined(BUILD_SPACER_NET) && !defined(BUILD_SPACER)
        const unsigned* const ptrVobFlag = reinterpret_cast<unsigned*>(PTR_OFFSET( vobInfo->Vob, GothicMemoryLocations::zCVob::Offset_Flags ));
        const VobBB vobBB = { vobInfo, min, max, ptrVobFlag };
#else
        const VobBB vobBB = { vobInfo, min, max };
#endif

        if ( vobInfo->IsIndoorVob ) {
            indoorVobs.push_back( vobBB );
        } else if ( vobInfo->VisualInfo->MeshSize < Engine::GAPI->GetRendererState().RendererSettings.SmallVobSize ) {
            smallVobs.push_back( vobBB );
        } else { 
            bigVobs.push_back( vobBB );
        }
    } else {
        children[indexOfChild]->Add( vobInfo );
    }
}

void Octree::Add( SkeletalVobInfo* skeletalVobInfo )
{
    const int indexOfChild = GetChildIndexThatVobFitsIn( skeletalVobInfo->Vob );

    if ( indexOfChild == -1 ) {
        if ( skeletalVobInfo->node )
            __debugbreak();
        assert( skeletalVobInfo->node == nullptr );
        skeletalVobInfo->node = this;
        const zTBBox3D bb = skeletalVobInfo->Vob->GetBBox();
        const __m128 min = _mm_set_ps( 1, bb.Min.z, bb.Min.y, bb.Min.x );
        const __m128 max = _mm_set_ps( 1, bb.Max.z, bb.Max.y, bb.Max.x );
        mobs.push_back( { skeletalVobInfo, min, max } );
    } else {
        children[indexOfChild]->Add( skeletalVobInfo );
    }
}

void Octree::Add( VobLightInfo* vobLightInfo )
{
    const int indexOfChild = GetChildIndexThatVobFitsIn( vobLightInfo->Vob );
    if ( indexOfChild == -1 ) {
        if ( vobLightInfo->node )
            __debugbreak();
        assert( vobLightInfo->node == nullptr );
        vobLightInfo->node = this;
        const zTBBox3D bb = vobLightInfo->Vob->GetBBox();
        const __m128 min = _mm_set_ps( 1, bb.Min.z, bb.Min.y, bb.Min.x );
        const __m128 max = _mm_set_ps( 1, bb.Max.z, bb.Max.y, bb.Max.x );
        lights.push_back( { vobLightInfo, min, max } );
    } else {
        children[indexOfChild]->Add( vobLightInfo );
    }
}

void Octree::Add( WorldMeshBatch worldMeshBatch )
{
    const int indexOfChild = GetChildIndexThatVobFitsIn( worldMeshBatch.GetAABBMin(), worldMeshBatch.GetAABBMax() );
    if ( indexOfChild == -1 ) {
        worldMeshBatches.push_back( worldMeshBatch );
    } else {
        children[indexOfChild]->Add( worldMeshBatch );
    }
}

void Octree::Add( const WorldMeshInfoMaterialInfo worldMeshInfoMaterialInfo )
{
    for ( int i = 0; i < 4; i++ ) {
        assert( worldMeshInfoMaterialInfo.m_mi->aabbMin.m128_f32[i] !=  FLT_MAX );
        assert( worldMeshInfoMaterialInfo.m_mi->aabbMax.m128_f32[i] != -FLT_MAX );
    }
    const int indexOfChild = GetChildIndexThatVobFitsIn( worldMeshInfoMaterialInfo.m_mi->aabbMin, worldMeshInfoMaterialInfo.m_mi->aabbMax );
    if ( indexOfChild == -1 ) {
        worldMeshes.push_back( worldMeshInfoMaterialInfo );
    } else {
        children[indexOfChild]->Add( worldMeshInfoMaterialInfo );
    }
}

void Octree::Add( WorldMeshInfoMaterialInfoCompact&& worldMeshInfoMaterialInfoCompact )
{
    const int indexOfChild = GetChildIndexThatVobFitsIn( worldMeshInfoMaterialInfoCompact.GetAABBMin(), worldMeshInfoMaterialInfoCompact.GetAABBMax() );
    if ( indexOfChild == -1 ) {
        worldMeshesCompact.emplace_back( worldMeshInfoMaterialInfoCompact );
    } else {
        children[indexOfChild]->Add( std::move(worldMeshInfoMaterialInfoCompact));
    }
}

void Octree::GetNodesInFrustrum( const OcclusionCulling& occlusionCulling, std::vector<const Octree*>& visibleNodesCache ) const
{
    visibleNodesCache.push_back( this ); // top of the tree is always visible
    if ( children[0] )
    {
        bool visibilityMask[8];
        for ( int i = 0; i < 8; i++ )
            visibilityMask[i] = occlusionCulling.IsInFrustum( childAABBMin[i], childAABBMax[i] );
        for ( int i = 0; i < 8; i++ ) {
            if (visibilityMask[i] ) 
                children[i]->GetNodesInFrustrum( occlusionCulling, visibleNodesCache ); // kmarecki todo: sprawdzaæ 8 dzieci na raz
        }
    }
}
template<class T>
void Octree::FastRemove( std::vector<T>& vec, int i )
{
    auto last = vec.end() - 1;
    auto toBeRemoved = vec.begin() + i;
    *toBeRemoved = std::move( *last );
    vec.pop_back();
}
template void Octree::FastRemove<VobInfo*>        ( std::vector<VobInfo*>&         vec, int i );
template void Octree::FastRemove<SkeletalVobInfo*>( std::vector<SkeletalVobInfo*>& vec, int i );
template void Octree::FastRemove<VobLightInfo*>   ( std::vector<VobLightInfo*>&    vec, int i );


template<OcclusionCulling::CameraType ct>
void Octree::GetNodesVisible( const OcclusionCulling& occlusionCulling, std::vector<const Octree*>& visibleNodesCache ) const
{
    visibleNodesCache.push_back( this ); // top of the tree is always visible
    if ( children[0] )
    {
        bool visibilityMask[8];
        for ( int i = 0; i < 8; i++ )
            visibilityMask[i] = occlusionCulling.IsVisible<ct>( childAABBMin[i], childAABBMax[i] );
        for ( int i = 0; i < 8; i++ ) {
            if (visibilityMask[i] )
                children[i]->GetNodesVisible<ct>( occlusionCulling, visibleNodesCache );
        }
    }
    return;
}

template void Octree::GetNodesVisible<OcclusionCulling::CameraType::MainCamera>( const OcclusionCulling& occlusionCulling, std::vector<const Octree*>& visibleNodesCache ) const;
template void Octree::GetNodesVisible<OcclusionCulling::CameraType::Sun>       ( const OcclusionCulling& occlusionCulling, std::vector<const Octree*>& visibleNodesCache ) const;

void Octree::GetNodesIntersectingAABB( __m128 aabbMin, __m128 aabbMax, std::vector<const Octree*>& nodesIntersectingCache ) const
{
    nodesIntersectingCache.push_back( this ); // top of the tree intersects everything
    if ( children[0] )
    {
        bool intersectingMask[8];
        for ( int i = 0; i < 8; i++ )
            intersectingMask[i] = Toolbox::AABBsOverlapping( aabbMin, aabbMax, childAABBMin[i], childAABBMax[i] );
        for ( int i = 0; i < 8; i++ ) {
            if ( intersectingMask[i] )
                children[i]->GetNodesIntersectingAABB      ( aabbMin, aabbMax, nodesIntersectingCache );
        }
    }
}

void Octree::GetNumVobsAtEachLevel( std::vector<int>& vec )
{
    GetNumVobsAtEachLevelInner( vec, 0 );
}

void Octree::Remove( const VobInfo* vobInfo )
{
    for ( unsigned i = 0; i < smallVobs.size(); i++ ) {
        if ( smallVobs[i].vob == vobInfo ) {
            FastRemove( smallVobs, i );
            return;
        }
    }
    for ( unsigned i = 0; i < bigVobs.size(); i++ ) {
        if ( bigVobs[i].vob == vobInfo ) {
            FastRemove( bigVobs, i );
            return;
        }
    }
    for ( unsigned i = 0; i < indoorVobs.size(); i++ ) {
        if ( indoorVobs[i].vob == vobInfo ) {
            FastRemove( indoorVobs, i );
            return;
        }
    }
    __debugbreak();
    abort();
}

void Octree::Remove( const SkeletalVobInfo* skeletalVobInfo )
{
    for ( unsigned i = 0; i < mobs.size(); i++ ) {
        if ( mobs[i].mob == skeletalVobInfo ) { 
            FastRemove( mobs, i );
            return;
        }
    }
    abort();
}


void Octree::Remove( const VobLightInfo* vobLightInfo )
{
    for ( unsigned i = 0; i < lights.size(); i++ ) {
        if ( lights[i].light == vobLightInfo ) {
            FastRemove( lights, i );
            return;
        }
    }
    abort();
}

void Octree::PrintStatistics() const
{
    int indoorVobsSize = 0;
    int smallVobsSize = 0;
    int bigVobsSize = 0;
    int mobsSize = 0;
    int lightsSize = 0;
    int wmbSize = 0;
    int wmiSize = 0;

    GetStatistics( indoorVobsSize, smallVobsSize, bigVobsSize, mobsSize, lightsSize, wmbSize, wmiSize );

    LogInfo() << "Octree statistics:\nindoorVobs: " << indoorVobsSize
        << "\n smallVobs: " << smallVobsSize
        << "\n bigVobs: " << bigVobsSize
        << "\n mobs: " << mobsSize
        << "\n lights: " << lightsSize
        << "\n wmbSize: " << wmbSize
        << "\n wmiSize: " << wmiSize << "\n";

}
