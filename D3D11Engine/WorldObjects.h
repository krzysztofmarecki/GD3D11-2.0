#pragma once
#pragma warning( push )
#pragma warning( disable : 26495 )

#include "pch.h"
#include "GothicGraphicsState.h"
#include "D3D11ConstantBuffer.h"
#include "D3D11Texture.h"
#include "zTypes.h"
#include "ConstantBufferStructs.h"
#include "zCPolygon.h"
#include "BaseShadowedPointLight.h"
#include "D3D11VertexBuffer.h"

class zCMaterial;
class zCPolygon;
class D3D11VertexBuffer;
class zCVob;
class zCTexture;
class zCLightmap;
struct zCModelNodeInst;
struct BspInfo;
class zCQuadMark;
struct MaterialInfo;

struct ParticleRenderInfo {
    GothicBlendStateInfo BlendState;
    int BlendMode;
};

struct ParticleInstanceInfo {
    float3 position;
    float4 color;
    float2 scale;
    int drawMode; // 0 = billboard, 1 = y-locked billboard, 2 = y-plane, 3 = velo aligned
    float3 velocity;
};

struct MeshKey {
    zCTexture* Texture;
    zCMaterial* Material;
    MaterialInfo* Info;
    //zCLightmap* Lightmap;
};

struct cmpMeshKey {
    bool operator()( const MeshKey& a, const MeshKey& b ) const {
        return (a.Texture < b.Texture);
    }
};

/*struct MeshKey
{
    zCMaterial* Material;
    zCLightmap* Lightmap;
};

struct cmpMeshKey {
    bool operator()(const MeshKey& a, const MeshKey& b) const
    {
        return (a.Material<b.Material) || (a.Material == b.Material && a.Lightmap<b.Lightmap);
    }
};*/

#if ENABLE_TESSELATION > 0
struct VisualTesselationSettings {
    VisualTesselationSettings() {
        buffer.VT_DisplacementStrength = 0.0f;
        buffer.VT_Roundness = 1.0f;
        buffer.VT_TesselationFactor = 0.0f;
        Constantbuffer = nullptr;
    }

    ~VisualTesselationSettings() {
        delete Constantbuffer;
    }

    struct Buffer {
        float VT_TesselationFactor;
        float VT_Roundness;
        float VT_DisplacementStrength;
        float VT_Time;
    };

    /** creates/updates the constantbuffer */
    void UpdateConstantbuffer();

    D3D11ConstantBuffer* Constantbuffer;
    std::string TesselationShader;
    Buffer buffer;
};
#endif

/** Holds information about a mesh, ready to be loaded into the renderer */
struct MeshInfo {
public:
    MeshInfo() {
        MeshVertexBuffer = nullptr;
        MeshIndexBuffer = nullptr;
        BaseIndexLocationMI = -1;
        MeshIndex = -1;
        NumIndicies = 0;
#if ENABLE_TESSELATION > 0
        MeshIndexBufferPNAEN = nullptr;
#endif
    }
    MeshInfo( const std::vector<ExVertexStruct>& unindexedTriangleList );

    virtual ~MeshInfo();

    /** Creates buffers for this mesh info */
    XRESULT Create( ExVertexStruct* vertices, unsigned int numVertices, VERTEX_INDEX* indices, unsigned int numIndices );

    const __m128 GetAABBMin() const { return aabbMin; }
    const __m128 GetAABBMax() const { return aabbMax; }

    const D3D11VertexBuffer* GetVB() const { return MeshVertexBuffer; }
    const D3D11VertexBuffer* GetIB() const { return MeshIndexBuffer; }

    D3D11VertexBuffer* MeshVertexBuffer;
    D3D11VertexBuffer* MeshIndexBuffer;

    // we only keep CPU copy for poly cache for local light shadows
    // I will get rid of it soon
    std::vector<ExVertexStruct> Vertices;
    std::vector<VERTEX_INDEX> Indices;
    int NumIndicies;

#if ENABLE_TESSELATION > 0
    D3D11VertexBuffer* MeshIndexBufferPNAEN;
    std::vector<VERTEX_INDEX> IndicesPNAEN;
    std::vector<ExVertexStruct> VerticesPNAEN;
#endif
    unsigned int BaseIndexLocationMI = -1;
    unsigned int MeshIndex;

    __m128 aabbMin = _mm_set_ps1(  FLT_MAX );
    __m128 aabbMax = _mm_set_ps1( -FLT_MAX );
};

struct WorldMeshInfoMaterialInfo {
    const MeshInfo* m_mi; // kmarecki: not owner, world's lifetime should be well defined, I will rewrite everything to shared_ptr later
    MeshKey m_meshKey;

    explicit WorldMeshInfoMaterialInfo( const MeshInfo* mi, MeshKey meshKey ) : m_mi( mi ), m_meshKey( meshKey ) {};
};

class WorldMeshInfoMaterialInfoCompact {
    D3D11VertexBuffer vb;
    D3D11VertexBuffer ib;
    __m128 aabbMin;
    __m128 aabbMax;
    unsigned numIndicies;

public:
    explicit WorldMeshInfoMaterialInfoCompact( const std::vector<ExVertexStruct>& uninexedVertexBuffer );

    const D3D11VertexBuffer& GetVB() const { return vb; }
    const D3D11VertexBuffer& GetIB() const { return ib; }

    const __m128 GetAABBMin() const { return aabbMin; }
    const __m128 GetAABBMax() const { return aabbMax; }
    const unsigned GetNumIndicies() const { return numIndicies; }
};

struct QuadMarkInfo {
    QuadMarkInfo() {
        Mesh = nullptr;
        NumVertices = 0;
    }

    ~QuadMarkInfo() {
        delete Mesh;
    }

    D3D11VertexBuffer* Mesh;
    int NumVertices;

    zCQuadMark* Visual;
    float3 Position;
};

/** Holds information about a skeletal mesh */
class zCMeshSoftSkin;
struct SkeletalMeshInfo {
    SkeletalMeshInfo() {
        MeshVertexBuffer = nullptr;
        MeshIndexBuffer = nullptr;
        visual = nullptr;
#if ENABLE_TESSELATION > 0
        MeshIndexBufferPNAEN = nullptr;
#endif
    }

    ~SkeletalMeshInfo();

    D3D11VertexBuffer* MeshVertexBuffer;
    D3D11VertexBuffer* MeshIndexBuffer;
    std::vector<ExSkelVertexStruct> Vertices;
    std::vector<VERTEX_INDEX> Indices;

#if ENABLE_TESSELATION > 0
    D3D11VertexBuffer* MeshIndexBufferPNAEN;
    std::vector<VERTEX_INDEX> IndicesPNAEN;
#endif

    /** Actual visual containing this */
    zCMeshSoftSkin* visual;
};

class zCVisual;
struct BaseVisualInfo {
    BaseVisualInfo() {
        Visual = nullptr;
    }

    virtual ~BaseVisualInfo() {
        for ( auto& [k, meshes] : Meshes ) {
            for ( MeshInfo* mi : meshes ) {
                delete mi;
            }
        }
    }

#if ENABLE_TESSELATION > 0
    /** Creates PNAEN-Info for all meshes if not already there */
    virtual void CreatePNAENInfo( bool softNormals = false ) {}

    /** Removes PNAEN info from this visual */
    virtual void ClearPNAENInfo();

    /** Saves the info for this visual */
    virtual void SaveMeshVisualInfo( const std::string& name );

    /** Loads the info for this visual */
    virtual void LoadMeshVisualInfo( const std::string& name );
#endif

    std::map<zCMaterial*, std::vector<MeshInfo*>> Meshes;

#if ENABLE_TESSELATION > 0
    /** Tesselation settings for this vob */
    VisualTesselationSettings TesselationInfo;
#endif

    /** "size" of the mesh. The distance between it's bbox min and bbox max */
    float MeshSize;

    /** Meshes bounding box */
    zTBBox3D BBox;

    /** Games visual */
    zCVisual* Visual;

    /** Name of this visual */
    std::string VisualName;
};

/** Holds the converted mesh of a VOB */
class zCProgMeshProto;
class zCTexture;
struct MeshVisualInfo : public BaseVisualInfo {
    MeshVisualInfo() {
        Visual = nullptr;
        MorphMeshVisual = nullptr;
        UnloadedSomething = false;
        FullMesh = nullptr;
    }

    ~MeshVisualInfo() {
        if ( MorphMeshVisual ) {
            zCObject_Release( MorphMeshVisual );
        }
        delete FullMesh;
    }

#if ENABLE_TESSELATION > 0
    /** Creates PNAEN-Info for all meshes if not already there */
    void CreatePNAENInfo( bool softNormals = false );
#endif

    std::map<MeshKey, std::vector<MeshInfo*>, cmpMeshKey> MeshesByTexture;

    // Vector of the MeshesByTexture-Map for faster access, since map iterations aren't Cache friendly
    std::vector<std::pair<MeshKey, std::vector<MeshInfo*>>> MeshesCached;

    //zCProgMeshProto* Visual;

    /** Full mesh of this */
    MeshInfo* FullMesh;

    /** This is true if we can't actually render something on this. TODO: Try to fix this! */
    bool UnloadedSomething;
    void* MorphMeshVisual;
};

/** Holds the converted mesh of a VOB */
class zCMeshSoftSkin;
class zCModel;
struct SkeletalMeshVisualInfo : public BaseVisualInfo {
    SkeletalMeshVisualInfo() {
        Visual = nullptr;
    }

    ~SkeletalMeshVisualInfo() {
        for ( auto& [k, meshes] : SkeletalMeshes ) {
            for ( SkeletalMeshInfo* smi : meshes ) {
                delete smi;
            }
        }
    }

    void ClearMeshes() {
        for ( auto& [k, meshes] : SkeletalMeshes )
            for ( SkeletalMeshInfo* smi : meshes )
                delete smi;

        for ( auto& [k, meshes] : Meshes )
            for ( MeshInfo* mi : meshes )
                delete mi;

        SkeletalMeshes.clear();
        Meshes.clear();
    }

#if ENABLE_TESSELATION > 0
    /** Creates PNAEN-Info for all meshes if not already there */
    void CreatePNAENInfo( bool softNormals = false );

    /** Removes PNAEN info from this visual */
    void ClearPNAENInfo();
#endif

    /** Submeshes of this visual */
    std::map<zCMaterial*, std::vector<SkeletalMeshInfo*>> SkeletalMeshes;
};

struct BaseVobInfo {
    virtual ~BaseVobInfo() {}
    /** Visual for this vob */
    BaseVisualInfo* VisualInfo;

    /** Vob the data came from */
    zCVob* Vob;
};

struct WorldMeshSectionInfo;
class Octree;
struct VobInfo : public BaseVobInfo {
    VobInfo() {
        //Vob = nullptr;
        VobConstantBuffer = nullptr;
        IsIndoorVob = false;
        VisibleInRenderPass = false;
        VobSection = nullptr;
        node = nullptr;
    }

    ~VobInfo() {
        //delete VisualInfo;
        delete VobConstantBuffer;
    }

    /** Updates the vobs constantbuffer */
    void UpdateVobConstantBuffer();

    /** Constantbuffer which holds this vobs world matrix */
    D3D11ConstantBuffer* VobConstantBuffer;

    /** Position the vob was at while being rendered last time */
    XMFLOAT3 LastRenderPosition;

    /** True if this is an indoor-vob */
    bool IsIndoorVob;

    /** Flag to see if this vob was drawn in the current render pass. Used to collect the same vob only once. */
    bool VisibleInRenderPass;

    /** Section this vob is in */
    WorldMeshSectionInfo* VobSection;

    /** Current world transform */
    XMFLOAT4X4 WorldMatrix;

    /** BSP-Node this is stored in */
    std::vector<BspInfo*> ParentBSPNodes;

    /** Color the underlaying polygon has */
    DWORD GroundColor;

    Octree* node;
};

struct VobBB {
    VobInfo* vob;
    __m128 aabbMin;
    __m128 aabbMax;
    // kmarecki: Currently (it could exist in Gothic's engine, we just don't intercept it)
    // there is no callback to detect when MASK_ShowVisual is changed, and it sadly can change after adding vob.
    // So we can't filter data up front when adding it to our tree, so instead of going through VobInfo*,
    // I store direct pointer to flags, thus cutting 1 level of indirection.
    // In my test case it reduces overhead of checking this flag for vobs from 1ms to 0.5ms @3770k Chronicles of Myrtana in the middle of the city on top of some buildings
#if !defined(BUILD_SPACER_NET) && !defined(BUILD_SPACER)
    const unsigned* pVobFlag;
#endif
};

struct SkeletalVobBB {
    struct SkeletalVobInfo* mob;
    __m128 aabbMin;
    __m128 aabbMax;
};

struct VobLightBB {
    struct VobLightInfo* light;
    __m128 aabbMin;
    __m128 aabbMax;
};

class zCVobLight;
class BaseShadowedPointLight;
struct VobLightInfo {
    VobLightInfo() {
        Vob = nullptr;
        LightShadowBuffers = nullptr;
        VisibleInRenderPass = false;
        IsPFXVobLight = false;
        IsIndoorVob = false;
        DynamicShadows = false;
        UpdateShadows = true;
        node = nullptr;
    }

    ~VobLightInfo() {
        delete LightShadowBuffers;
    }

    /** Vob the data came from */
    zCVobLight* Vob;

    /** Flag to see if this vob was drawn in the current render pass. Used to collect the same vob only once. */
    bool VisibleInRenderPass;
    bool IsPFXVobLight;

    /** True if this is an indoor-vob */
    bool IsIndoorVob;

    /** BSP-Node this is stored in */
    std::vector<BspInfo*> ParentBSPNodes;

    /** Buffers for doing shadows on this light */
    BaseShadowedPointLight* LightShadowBuffers;
    bool DynamicShadows; // Whether this light should be able to have dynamic shadows
    bool UpdateShadows; // Whether to update this lights shadows on the next occasion

    /** Position where we were rendered the last time */
    XMFLOAT3 LastRenderedPosition;

    Octree* node;
};


/** Holds the converted mesh of a VOB */
struct SkeletalVobInfo : public BaseVobInfo {
    SkeletalVobInfo() {
        Vob = nullptr;
        VisualInfo = nullptr;
        VisibleInRenderPass = false;
        VobConstantBuffer = nullptr;
        node = nullptr;
    }

    ~SkeletalVobInfo() {
        //delete VisualInfo;

        for ( auto& [k, meshes] : NodeAttachments ) {
            for ( MeshVisualInfo* mvi : meshes ) {
                delete mvi;
            }
        }

        delete VobConstantBuffer;
    }

    /** Updates the vobs constantbuffer */
    void UpdateVobConstantBuffer();

    /** Constantbuffer which holds this vobs world matrix */
    D3D11ConstantBuffer* VobConstantBuffer;

    /** Map of visuals attached to nodes */
    std::map<int, std::vector<MeshVisualInfo*>> NodeAttachments;

    /** Flag to see if this vob was drawn in the current render pass. Used to collect the same vob only once. */
    bool VisibleInRenderPass;

    /** Current world transform */
    XMFLOAT4X4 WorldMatrix;

    /** BSP-Node this is stored in */
    std::vector<BspInfo*> ParentBSPNodes;

    Octree* node;
};

struct SectionInstanceCache {
    SectionInstanceCache() {

    }

    ~SectionInstanceCache();

    /** Clears the cache for the given progmesh */
    void ClearCacheForStatic( MeshVisualInfo* pm );

    std::map<MeshVisualInfo*, std::vector<VS_ExConstantBuffer_PerInstance>> InstanceCacheData;
    std::map<MeshVisualInfo*, D3D11VertexBuffer*> InstanceCache;
};

class D3D11Texture;

/** Describes a world-section for the renderer */
struct WorldMeshSectionInfo {
    WorldMeshSectionInfo() {
        BoundingBox.Min = XMFLOAT3( FLT_MAX, FLT_MAX, FLT_MAX );
        BoundingBox.Max = XMFLOAT3( -FLT_MAX, -FLT_MAX, -FLT_MAX );
        FullStaticMesh = nullptr;
    }

    ~WorldMeshSectionInfo() {
        for ( auto& [k, mesh] : WorldMeshes ) {
            delete mesh;
        }

        for ( auto& [k, mesh] : SuppressedMeshes ) {
            delete mesh;
        }

        for ( auto& [texture, meshes] : WorldMeshesByCustomTexture ) {
            delete texture; // Meshes are stored in "WorldMeshes". Only delete the texture
        }

        for ( VobInfo* vob : Vobs ) {
            delete vob;
        }

        for ( zCPolygon* poly : SectionPolygons ) {
            delete poly;
        }

        delete FullStaticMesh;
    }

    /** Saves this sections mesh to a file */
    void SaveSectionMeshToFile( const std::string& name );

#if ENABLE_TESSELATION > 0
    /** Saves the mesh infos for this section */
    void SaveMeshInfos( const std::string& worldName, INT2 sectionPos );

    /** Saves the mesh infos for this section */
    void LoadMeshInfos( const std::string& worldName, INT2 sectionPos );
#endif

    std::map<MeshKey, MeshInfo*, cmpMeshKey> WorldMeshes; 
    std::map<D3D11Texture*, std::vector<MeshInfo*>> WorldMeshesByCustomTexture;
    std::map<zCMaterial*, std::vector<MeshInfo*>> WorldMeshesByCustomTextureOriginal;
    std::map<MeshKey, MeshInfo*, cmpMeshKey> SuppressedMeshes;
    std::list<VobInfo*> Vobs;

    /** Loaded ocean-polys of this section */
    std::vector<XMFLOAT3> OceanPoints;

    // This is filled in case we have loaded a custom worldmesh
    std::vector<zCPolygon*> SectionPolygons;

    /** The whole section as one single mesh, without alpha-test materials */
    MeshInfo* FullStaticMesh;

    /** This sections bounding box */
    zTBBox3D BoundingBox;

    /** XY-Coord on the section array */
    INT2 WorldCoordinates;

    SectionInstanceCache InstanceCache;

    unsigned int BaseIndexLocationWMSI;
    unsigned int NumIndices;
};

class zCBspTree;
class zCWorld;
struct WorldInfo {
    WorldInfo() {
        BspTree = nullptr;
        CustomWorldLoaded = false;
    }

    zCBspTree* BspTree;
    zCWorld* MainWorld;
    std::string WorldName;
    bool CustomWorldLoaded;
};


struct WorldMeshBatch {
    enum LoD {
        MainCameraLoD0 = 0,
        MainCameraLoD1,
        MainCameraLoD2,
        //MainCameraLoD3,
        ShadowMapLoD0,
        //ShadowMapLoD1,
        COUNT,
        MAIN_CAMERA_COUNT = 3,
        SHADOW_MAP_COUNT = 1,
        MOST_DETAILED_LOD = 0
    };

    const static float LOD_SIZE[WorldMeshBatch::LoD::COUNT];

    WorldMeshBatch( const std::vector<float3>& notIndexedVertexBuffer );
    WorldMeshBatch( std::array<std::vector<unsigned int>, LoD::COUNT> indicies, std::array<std::vector<float4>, LoD::COUNT> verticies, std::array<__m128, LoD::COUNT> aabbMin, std::array<__m128, LoD::COUNT> aabbMax );


    __m128 GetAABBMin(int lod = LoD::MOST_DETAILED_LOD ) const { return aabbMin[lod]; }
    __m128 GetAABBMax(int lod = LoD::MOST_DETAILED_LOD) const { return aabbMax[lod]; }
    const std::vector<unsigned int>& GetIndicies(int lod) const { return indicies[lod]; }
    const std::vector<float4>& GetVerticies(int lod) const { return verticies[lod]; }

private:
    std::array<std::vector<unsigned int>, LoD::COUNT> indicies;
    std::array<std::vector<float4>, LoD::COUNT> verticies;
    std::array<__m128, LoD::COUNT> aabbMin;
    std::array<__m128, LoD::COUNT> aabbMax;
};

#pragma warning( pop )
