#pragma once
#include "zTypes.h"
#include "Types.h"
#include <vector>
#include "D3D11Texture.h"

class MaskedOcclusionCulling;

class OcclusionCulling {
    class Frustum {
    public:
        Frustum( XMMATRIX viewProj );
        bool IsInFrustum( __m128 min, __m128 max ) const;
        bool IsInFrustum( zTBBox3D bb ) const;
    private:
        __m128 planes[6];
        __m128 frustumPlanesMaskGreaterThanZero[6];
        __m128 frustumPlanesMaskLessThanEqualZero[6];
        __m128 frustumPointsMin;
        __m128 frustumpointsMax;
    };

public:
    OcclusionCulling();
    ~OcclusionCulling();

    void BeginFrame(unsigned width, unsigned height, float nearPlane, XMMATRIX viewProj);

    enum class CameraType {
        MainCamera,
        Sun
    };

    template<CameraType ct>
    bool IsVisible( __m128 min, __m128 max ) const;
    template<CameraType ct>
    bool IsVisible( zTBBox3D bb ) const;

    bool IsInFrustum( __m128 min, __m128 max ) const { return frustum.IsInFrustum( min, max ); };
    bool IsInFrustum( zTBBox3D bb ) const { return frustum.IsInFrustum( bb ); };

    INT2 GetResolution() const;

    void RenderOccluders( const std::vector<float4>& vb, const std::vector<unsigned int>& ib, const unsigned offset, const unsigned numTriangles, const bool ortho );

    D3D11Texture GetVisualizationTexture();

    void TransformVertices( const std::vector<float4>& vbIn, std::vector<float4>& vbOut);

private:
    MaskedOcclusionCulling* moc;
    XMMATRIX viewProj;
    XMFLOAT4X4 viewProj4x4;
    float nearPlaneConservative;
    __m128 ndc_triangle_offset;
    Frustum frustum;
};
