#include "pch.h"
#include "WorldObjects.h"
#include "GothicAPI.h"
#include "Engine.h"
#include "BaseGraphicsEngine.h"
#include "zCVob.h"
#include "zCMaterial.h"
#include "zCTexture.h"

const int VISUALINFO_VERSION = 5;

// data for Chronicles of Myrtana 1.11, with alpha blends and alpha clipps already filtered out
// 942082 triangles
// 1307 triangles with area equal to 0
// areas for given percentile:
// 10: 263
// 20: 797
// 30: 1762
// 40: 3363
// 50: 5957
// 60: 11515
// 70: 22304
// 80: 40906
// 90: 80646
// you can check those numbers in void CreateOctree

const float WorldMeshBatch::LOD_SIZE[] = {
    /*WorldMeshBatch::LoD::MainCameraLoD0*/  1'800, // walls are rather without holes;
    /*WorldMeshBatch::LoD::MainCameraLoD1*/  6'000, // some holles
    /*WorldMeshBatch::LoD::MainCameraLoD2*/  22'000, // big triangles from houses are left, a bit of holes in terrain
                                                     // kmarecki todo: holes in Archolos' City walls
     /*WorldMeshBatch::LoD::ShadowMapLoD0*/  22'000
};


/** Updates the vobs constantbuffer */
void VobInfo::UpdateVobConstantBuffer() {
    VS_ExConstantBuffer_PerInstance cb;
    XMStoreFloat4x4( &cb.World, Vob->GetWorldMatrixXM() );

    VobConstantBuffer->UpdateBuffer( &cb );

    XMStoreFloat3( &LastRenderPosition, Vob->GetPositionWorldXM() );
    WorldMatrix = cb.World;

    // Colorize the vob according to the underlaying polygon
    if ( IsIndoorVob ) {
        // All lightmapped polys have this color, so just use it
        GroundColor = DEFAULT_LIGHTMAP_POLY_COLOR;
    } else {
        // Get the color of the first found feature of the ground poly
        GroundColor = Vob->GetGroundPoly() ? Vob->GetGroundPoly()->getFeatures()[0]->lightStatic : 0xFFFFFFFF;
    }

    //&WorldMatrix = XMMatrixTranspose(XMLoadFloat4x4(&cb.World));
}

/** Updates the vobs constantbuffer */
void SkeletalVobInfo::UpdateVobConstantBuffer() {
    VS_ExConstantBuffer_PerInstance cb;
    XMStoreFloat4x4( &cb.World, Vob->GetWorldMatrixXM() );

    WorldMatrix = cb.World;

    if ( !VobConstantBuffer )
        Engine::GraphicsEngine->CreateConstantBuffer( &VobConstantBuffer, &cb, sizeof( cb ) );
    else
        VobConstantBuffer->UpdateBuffer( &cb );
}

#if ENABLE_TESSELATION > 0
/** creates/updates the constantbuffer */
void VisualTesselationSettings::UpdateConstantbuffer() {
    if ( Constantbuffer ) {
        Constantbuffer->UpdateBuffer( &buffer );
    } else {
        Engine::GraphicsEngine->CreateConstantBuffer( &Constantbuffer, &buffer, sizeof( buffer ) );
    }
}
#endif

#if ENABLE_TESSELATION > 0
/** Creates PNAEN-Info for all meshes if not already there */
void SkeletalMeshVisualInfo::CreatePNAENInfo( bool softNormals ) {
    for ( std::map<zCMaterial*, std::vector<SkeletalMeshInfo*>>::iterator it = SkeletalMeshes.begin(); it != SkeletalMeshes.end(); it++ ) {
        for ( unsigned int i = 0; i < it->second.size(); i++ ) {
            if ( it->second[i]->IndicesPNAEN.empty() )
                WorldConverter::CreatePNAENInfoFor( it->second[i], Meshes[it->first][i], softNormals );
        }
    }
}

/** Removes PNAEN info from this visual */
void SkeletalMeshVisualInfo::ClearPNAENInfo() {
    for ( std::map<zCMaterial*, std::vector<SkeletalMeshInfo*>>::iterator it = SkeletalMeshes.begin(); it != SkeletalMeshes.end(); it++ ) {
        for ( unsigned int i = 0; i < it->second.size(); i++ ) {
            delete it->second[i]->MeshIndexBufferPNAEN;
            it->second[i]->MeshIndexBufferPNAEN = nullptr;

            it->second[i]->IndicesPNAEN.clear();
        }
    }

    BaseVisualInfo::ClearPNAENInfo();
}
#endif

#if ENABLE_TESSELATION > 0
/** Creates PNAEN-Info for all meshes if not already there */
void MeshVisualInfo::CreatePNAENInfo( bool softNormals ) {
    for ( std::map<zCMaterial*, std::vector<MeshInfo*>>::iterator it = Meshes.begin(); it != Meshes.end(); it++ ) {
        for ( unsigned int i = 0; i < it->second.size(); i++ ) {
            if ( it->second[i]->IndicesPNAEN.empty() )
                WorldConverter::CreatePNAENInfoFor( it->second[i], softNormals );
        }
    }
}

/** Removes PNAEN info from this visual */
void BaseVisualInfo::ClearPNAENInfo() {
    for ( std::map<zCMaterial*, std::vector<MeshInfo*>>::iterator it = Meshes.begin(); it != Meshes.end(); it++ ) {
        for ( unsigned int i = 0; i < it->second.size(); i++ ) {
            delete it->second[i]->MeshIndexBufferPNAEN;
            it->second[i]->MeshIndexBufferPNAEN = nullptr;

            it->second[i]->VerticesPNAEN.clear();
            it->second[i]->IndicesPNAEN.clear();
        }
    }
}

/** Saves the info for this visual */
void BaseVisualInfo::SaveMeshVisualInfo( const std::string& name ) {
    FILE* f = fopen( ("system\\GD3D11\\meshes\\infos\\" + name + ".vi").c_str(), "wb" );

    if ( !f ) {
        LogError() << "Failed to open file '" << ("system\\GD3D11\\meshes\\infos\\" + name + ".vi") << "' for writing! Make sure the game runs in Admin mode "
            "to get the rights to write to that directory!";

        return;
    }
    char WriteBuffer[sizeof( int ) + sizeof( TesselationInfo )] = {};

    // Write the version first
    memcpy( WriteBuffer, &VISUALINFO_VERSION, sizeof( int ) );

    // Then the TesselationInfo
    memcpy( WriteBuffer + sizeof( int ), &TesselationInfo.buffer, sizeof( TesselationInfo.buffer ) );

    fwrite( WriteBuffer, 1, sizeof( WriteBuffer ), f );
    Toolbox::SaveStringToFILE( f, TesselationInfo.TesselationShader );

    fclose( f );
}

/** Loads the info for this visual */
void BaseVisualInfo::LoadMeshVisualInfo( const std::string& name ) {
    FILE* f = fopen( ("system\\GD3D11\\meshes\\infos\\" + name + ".vi").c_str(), "rb" );

    if ( !f ) {
        // Silently fail here, since it is totally valid for a visual to not have an info-file
        return;
    }

    char ReadBuffer[sizeof( int ) + sizeof( TesselationInfo )];
    fread( ReadBuffer, 1, sizeof( ReadBuffer ), f );

    // Read the TesselationInfo
    memcpy( &TesselationInfo.buffer, ReadBuffer + sizeof( int ), sizeof( TesselationInfo.buffer ) );
    TesselationInfo.TesselationShader = Toolbox::LoadStringFromFILE( f );

    TesselationInfo.UpdateConstantbuffer();

    fclose( f );
}
#endif

SectionInstanceCache::~SectionInstanceCache() {
    for ( auto& [mvi, vertexBuffer] : InstanceCache ) {
        delete vertexBuffer;
    }
}

MeshInfo::MeshInfo( const std::vector<ExVertexStruct>& unindexedTriangleList ) : MeshInfo()
{
    WorldConverter::IndexVertices( unindexedTriangleList.data(), unindexedTriangleList.size(), Vertices, Indices);

    aabbMin = _mm_set_ps1( FLT_MAX );
    aabbMax = _mm_set_ps1( -FLT_MAX );
    for ( const ExVertexStruct& vtx : Vertices ) {
        const __m128 pos = _mm_set_ps( 1, vtx.Position.z, vtx.Position.y, vtx.Position.x );
        aabbMin = _mm_min_ps( aabbMin, pos );
        aabbMax = _mm_max_ps( aabbMax, pos );
    }

    // Create the buffers
    Engine::GraphicsEngine->CreateVertexBuffer( &MeshVertexBuffer );
    Engine::GraphicsEngine->CreateVertexBuffer( &MeshIndexBuffer );

    // Generate normals
    WorldConverter::GenerateVertexNormals( Vertices, Indices );

    // Optimize faces
    MeshVertexBuffer->OptimizeFaces( Indices.data(),
        reinterpret_cast<byte*>(Vertices.data()),
        Indices.size(),
        Vertices.size(),
        sizeof( ExVertexStruct ) );

    // Then optimize vertices
    MeshVertexBuffer->OptimizeVertices( Indices.data(),
        reinterpret_cast<byte*>(Vertices.data()),
        Indices.size(),
        Vertices.size(),
        sizeof( ExVertexStruct ) );

    // Init and fill them
    NumIndicies = Indices.size();
    MeshVertexBuffer->Init( Vertices.data(), Vertices.size() * sizeof( ExVertexStruct ), D3D11VertexBuffer::B_VERTEXBUFFER, D3D11VertexBuffer::U_IMMUTABLE );
    MeshIndexBuffer-> Init( Indices.data(),  Indices.size()  * sizeof( VERTEX_INDEX ),   D3D11VertexBuffer::B_INDEXBUFFER, D3D11VertexBuffer::U_IMMUTABLE );
}

MeshInfo::~MeshInfo() {
    //Engine::GAPI->GetRendererState().RendererInfo.VOBVerticesDataSize -= Indices.size() * sizeof(VERTEX_INDEX);
    //Engine::GAPI->GetRendererState().RendererInfo.VOBVerticesDataSize -= Vertices.size() * sizeof(ExVertexStruct);

    delete MeshVertexBuffer;
    delete MeshIndexBuffer;
#if ENABLE_TESSELATION > 0
    delete MeshIndexBufferPNAEN;
#endif
}

SkeletalMeshInfo::~SkeletalMeshInfo() {
    Engine::GAPI->GetRendererState().RendererInfo.SkeletalVerticesDataSize -= Indices.size() * sizeof( VERTEX_INDEX );
    Engine::GAPI->GetRendererState().RendererInfo.SkeletalVerticesDataSize -= Vertices.size() * sizeof( ExSkelVertexStruct );

    delete MeshVertexBuffer;
    delete MeshIndexBuffer;
#if ENABLE_TESSELATION > 0
    delete MeshIndexBufferPNAEN;
#endif
}

/** Clears the cache for the given progmesh */
void SectionInstanceCache::ClearCacheForStatic( MeshVisualInfo* pm ) {
    if ( InstanceCache.find( pm ) != InstanceCache.end() ) {
        D3D11VertexBuffer* vb = InstanceCache[pm];
        delete vb;
        InstanceCache[pm] = nullptr;
        InstanceCacheData[pm].clear();
    }
}

/** Saves this sections mesh to a file */
void WorldMeshSectionInfo::SaveSectionMeshToFile( const std::string& name ) {
    FILE* f;
    fopen_s( &f, name.c_str(), "wb" );

    if ( !f )
        return;
}

#if ENABLE_TESSELATION > 0
/** Saves the mesh infos for this section */
void WorldMeshSectionInfo::SaveMeshInfos( const std::string& worldName, INT2 sectionPos ) {
    for ( auto it = WorldMeshes.begin(); it != WorldMeshes.end(); it++ ) {
        // TODO: Custom mesh!
        if ( it->first.Texture ) {
            std::string tx = it->first.Texture->GetNameWithoutExt();
            std::string name = "WS_" + worldName + "_" + std::to_string( sectionPos.x ) + "_" + std::to_string( sectionPos.y ) + "_" + tx;

            if ( it->second->SaveInfo ) /// Save only if marked dirty
                it->second->SaveWorldMeshInfo( name );
        }
    }
}

/** Saves the mesh infos for this section */
void WorldMeshSectionInfo::LoadMeshInfos( const std::string& worldName, INT2 sectionPos ) {
    for ( auto it = WorldMeshes.begin(); it != WorldMeshes.end(); it++ ) {
        // TODO: Custom mesh!
        if ( it->first.Texture ) {
            std::string tx = it->first.Texture->GetNameWithoutExt();
            std::string name = "WS_" + worldName + "_" + std::to_string( sectionPos.x ) + "_" + std::to_string( sectionPos.y ) + "_" + tx;

            it->second->LoadWorldMeshInfo( name );
        }
    }
}
#endif

/** Creates buffers for this mesh info */
XRESULT MeshInfo::Create( ExVertexStruct* vertices, unsigned int numVertices, VERTEX_INDEX* indices, unsigned int numIndices ) {
    Vertices.resize( numVertices );
    memcpy( &Vertices[0], vertices, numVertices * sizeof( ExVertexStruct ) );

    Indices.resize( numIndices );
    memcpy( &Indices[0], indices, numIndices * sizeof( VERTEX_INDEX ) );

    // Create the buffers
    Engine::GraphicsEngine->CreateVertexBuffer( &MeshVertexBuffer );
    Engine::GraphicsEngine->CreateVertexBuffer( &MeshIndexBuffer );

    // Init and fill it
    MeshVertexBuffer->Init( vertices, numVertices * sizeof( ExVertexStruct ) );
    MeshIndexBuffer->Init( indices, numIndices * sizeof( VERTEX_INDEX ), D3D11VertexBuffer::B_INDEXBUFFER );

    Engine::GAPI->GetRendererState().RendererInfo.VOBVerticesDataSize += numVertices * sizeof( ExVertexStruct );
    Engine::GAPI->GetRendererState().RendererInfo.VOBVerticesDataSize += numIndices * sizeof( VERTEX_INDEX );

    return XR_SUCCESS;
}

WorldMeshBatch::WorldMeshBatch(std::array<std::vector<unsigned int>, LoD::COUNT> indicies, std::array<std::vector<float4>, LoD::COUNT> verticies, std::array<__m128, LoD::COUNT> aabbMin, std::array<__m128, LoD::COUNT> aabbMax)
    : indicies(indicies), verticies(verticies), aabbMin(aabbMin), aabbMax(aabbMax)
{
    [[maybe_unused]] bool d = false;
    for (int i = 0; i < WorldMeshBatch::LoD::COUNT; i++) {
        if (indicies[i].size() % 3 != 0) {
            __debugbreak();
            std::abort();
        }
    }
}

WorldMeshBatch::WorldMeshBatch( const std::vector<float3>& notIndexedVertexBuffer )
{
    assert( (notIndexedVertexBuffer.size() % 3) == 0 );

    for ( int lod = 0; lod < LoD::COUNT; lod++ ) {
        std::vector<float4> notIndexedVertexBufferFiltered;
        for ( unsigned i = 0; i < notIndexedVertexBuffer.size(); i += 3 ) {
            const float3 p0 = notIndexedVertexBuffer[i + 0];
            const float3 p1 = notIndexedVertexBuffer[i + 1];
            const float3 p2 = notIndexedVertexBuffer[i + 2];

            if ( Toolbox::CalculateTriangleArea( p0, p1, p2 ) >= WorldMeshBatch::LOD_SIZE[lod] ) {
                notIndexedVertexBufferFiltered.push_back( p0 );
                notIndexedVertexBufferFiltered.push_back( p1 );
                notIndexedVertexBufferFiltered.push_back( p2 );
            }
        }

        WorldConverter::IndexVertices( notIndexedVertexBufferFiltered.data(), notIndexedVertexBufferFiltered.size(), verticies[lod], indicies[lod] );
        aabbMin[lod] = _mm_set_ps1( FLT_MAX );
        aabbMax[lod] = _mm_set_ps1( -FLT_MAX );
        for ( const float4& f4 : verticies[lod] ) {
            const __m128 pos = _mm_set_ps( f4.w, f4.z, f4.y, f4.x );
            aabbMin[lod] = _mm_min_ps( aabbMin[lod], pos );
            aabbMax[lod] = _mm_max_ps( aabbMax[lod], pos );
        }
    }


}

WorldMeshInfoMaterialInfoCompact::WorldMeshInfoMaterialInfoCompact( const std::vector<ExVertexStruct>& uninexedVertexBuffer )
{
    assert( uninexedVertexBuffer.size() );
    assert( uninexedVertexBuffer.size() % 3 == 0 );

    std::vector<VERTEX_INDEX> indexBuffer;
    std::vector<ExVertexStruct> indexedVertexBuffer;
    WorldConverter::IndexVertices( uninexedVertexBuffer.data(), uninexedVertexBuffer.size(), indexedVertexBuffer, indexBuffer );

    aabbMin = _mm_set_ps1( FLT_MAX );
    aabbMax = _mm_set_ps1( -FLT_MAX );
    for ( const ExVertexStruct& vtx : indexedVertexBuffer ) {
        const __m128 pos = _mm_set_ps( 1, vtx.Position.z, vtx.Position.y, vtx.Position.x );
        aabbMin = _mm_min_ps( aabbMin, pos );
        aabbMax = _mm_max_ps( aabbMax, pos );
    }

    vb.Init( indexedVertexBuffer.data(), indexedVertexBuffer.size() * sizeof( ExVertexStruct ), D3D11VertexBuffer::B_VERTEXBUFFER, D3D11VertexBuffer::U_IMMUTABLE );
    ib.Init( indexBuffer.data(),         indexBuffer        .size() * sizeof( VERTEX_INDEX ),   D3D11VertexBuffer::B_INDEXBUFFER,  D3D11VertexBuffer::U_IMMUTABLE );

}
