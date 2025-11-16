#include "OcclusionCulling.h"
#include <dxgi1_5.h>
#include "D3D11GraphicsEngine.h"
#include <chrono>
#include "zCCamera.h"

#include "MaskedOcclusionCulling.h"
#pragma comment(lib, "MaskedOcclusionCulling.lib")

float dotm128( __m128 a, __m128 b ) {
    __m128 mul = _mm_mul_ps( a, b );
    __m128 shuf1 = _mm_shuffle_ps( mul, mul, _MM_SHUFFLE( 2, 3, 0, 1 ) );
    __m128 sum1 = _mm_add_ps( mul, shuf1 );
    __m128 shuf2 = _mm_shuffle_ps( sum1, sum1, _MM_SHUFFLE( 1, 0, 3, 2 ) );
    __m128 dots = _mm_add_ps( sum1, shuf2 );

    return _mm_cvtss_f32( dots );
}

OcclusionCulling::OcclusionCulling() : frustum( XMMATRIX() ), // invlid matrix, BeginFrame has to be called before before visibility testing
                                       moc( MaskedOcclusionCulling::Create() ) {}


OcclusionCulling::~OcclusionCulling()
{
    MaskedOcclusionCulling::Destroy( moc );
}

void OcclusionCulling::BeginFrame( unsigned width, unsigned height, float nearPlane, XMMATRIX viewProj )
{
    moc->SetResolution( width, height );
    moc->SetNearClipPlane( nearPlane );
    moc->ClearBuffer();
    this->frustum = Frustum( viewProj );
    this->viewProj = viewProj;
    XMStoreFloat4x4( &this->viewProj4x4, viewProj );
    nearPlaneConservative = nearPlane;
    ndc_triangle_offset = _mm_set_ps( 0, 0, 1.f / height, 1.f / width );
}

template<OcclusionCulling::CameraType ct>
bool OcclusionCulling::IsVisible( zTBBox3D bb ) const
{
    __m128 min = _mm_set_ps( 1, bb.Min.z, bb.Min.y, bb.Min.x );
    __m128 max = _mm_set_ps( 1, bb.Max.z, bb.Max.y, bb.Max.x );

    return OcclusionCulling::IsVisible<ct>( min, max );
}
template bool OcclusionCulling::IsVisible<OcclusionCulling::CameraType::MainCamera>( zTBBox3D bb ) const;
template bool OcclusionCulling::IsVisible<OcclusionCulling::CameraType::Sun>       ( zTBBox3D bb ) const;

INT2 OcclusionCulling::GetResolution() const
{
    unsigned w;
    unsigned h;
    moc->GetResolution( w, h );
    return INT2(w, h);
}
template<OcclusionCulling::CameraType ct>
bool OcclusionCulling::IsVisible( __m128 min, __m128 max ) const
{

    {
        const bool isInFrustum = frustum.IsInFrustum( min, max );
        if ( !isInFrustum ) 
        {
            return isInFrustum;
        }
    }

    if ( !Engine::GAPI->GetRendererState().RendererSettings.EnableOcclusionCulling )
        return true;


    zTBBox3D bb;
    bb.Min = { min.m128_f32[0], min.m128_f32[1], min.m128_f32[2] };
    bb.Max = { max.m128_f32[0], max.m128_f32[1], max.m128_f32[2] };

    __m128 bbVertexBuffer[8];
    bbVertexBuffer[0] = min;// _mm_set_ps( 1, bb.Min.z, bb.Min.y, bb.Min.x );
    bbVertexBuffer[1] = _mm_set_ps( 1, bb.Max.z, bb.Min.y, bb.Min.x );
    bbVertexBuffer[2] = _mm_set_ps( 1, bb.Min.z, bb.Min.y, bb.Max.x );
    bbVertexBuffer[3] = _mm_set_ps( 1, bb.Max.z, bb.Min.y, bb.Max.x );
    bbVertexBuffer[4] = _mm_set_ps( 1, bb.Min.z, bb.Max.y, bb.Min.x );
    bbVertexBuffer[5] = _mm_set_ps( 1, bb.Max.z, bb.Max.y, bb.Min.x );
    bbVertexBuffer[6] = _mm_set_ps( 1, bb.Min.z, bb.Max.y, bb.Max.x );
    bbVertexBuffer[7] = max;// _mm_set_ps( 1, bb.Max.z, bb.Max.y, bb.Max.x );

    __m128 bbVertexBufferNDC[8];

    for ( int i = 0; i < 8; ++i ) {
        const __m128 bbVertexBufferClip = XMVector4Transform( bbVertexBuffer[i], this->viewProj );
        const float w = XMVectorGetW( bbVertexBufferClip );
        bbVertexBufferNDC[i] = XMVectorDivide( bbVertexBufferClip, XMVectorSet( w, w, w, 1 ) );
    }

    __m128 ndc_min = _mm_set_ps1( FLT_MAX );
    __m128 ndc_max = _mm_set_ps1( -FLT_MAX );
    for ( int i = 0; i < 8; ++i ) {
        ndc_min = _mm_min_ps( ndc_min, bbVertexBufferNDC[i] );
        ndc_max = _mm_max_ps( ndc_max, bbVertexBufferNDC[i] );
    }
    // kmarecki 16.11.25: half pixel to each should be enough, but at that point I don't have time to retest
    ndc_min = _mm_sub_ps( ndc_min, ndc_triangle_offset ); 
    ndc_max = _mm_add_ps( ndc_max, ndc_triangle_offset );
 

    // for perspective, it's linear depth, for ortho it's normalized depth
    float depth_for_testing;
    if constexpr ( ct == OcclusionCulling::CameraType::MainCamera )
        depth_for_testing = ndc_min.m128_f32[3];
    else if constexpr ( ct == OcclusionCulling::CameraType::Sun )         {
        depth_for_testing = ndc_max.m128_f32[2];

    }
            
    MaskedOcclusionCulling::CullingResult resultTriangleNDC;

    // for main camera, everything that passes near plan has to be counted as visible
    // for ortho, for correctness, camera has to be just outside the all geometry, so we don't lose shadows
    //      i.e. nothing ever crosses near plane, so this check is not needed
    if constexpr ( ct == OcclusionCulling::CameraType::MainCamera ) {
        if ( depth_for_testing < nearPlaneConservative ) {
            resultTriangleNDC = MaskedOcclusionCulling::CullingResult::VISIBLE;
        }
        else {
            resultTriangleNDC = moc->TestRect( ndc_min.m128_f32[0], ndc_min.m128_f32[1], ndc_max.m128_f32[0], ndc_max.m128_f32[1], depth_for_testing, false );
        }
    } else {
        resultTriangleNDC     = moc->TestRect( ndc_min.m128_f32[0], ndc_min.m128_f32[1], ndc_max.m128_f32[0], ndc_max.m128_f32[1], depth_for_testing, true );
    }
    return resultTriangleNDC == MaskedOcclusionCulling::CullingResult::VISIBLE;
}

template bool OcclusionCulling::IsVisible< OcclusionCulling::CameraType::MainCamera>( __m128 min, __m128 max ) const;
template bool OcclusionCulling::IsVisible< OcclusionCulling::CameraType::Sun>       ( __m128 min, __m128 max ) const;

void OcclusionCulling::RenderOccluders( const std::vector<float4>& vb, const std::vector<unsigned int>& ib, const unsigned offset, const unsigned numTriangles, const bool ortho )
{
    // Intel's rasterizer produces lot's of holes on triangle edges (despite having QUICK_MASK disabled)
    // in order to patch them up, I disable backface culling, turning it on saves only ~15% anyway
    auto layout = MaskedOcclusionCulling::VertexLayout( 16, 4, 12 );
    MaskedOcclusionCulling::BackfaceWinding faceCulling = MaskedOcclusionCulling::BackfaceWinding::BACKFACE_NONE; 
    if ( ortho ) {
        layout = MaskedOcclusionCulling::VertexLayout( 16, 4, 8 );
        faceCulling = MaskedOcclusionCulling::BackfaceWinding::BACKFACE_CW; // since we cull front faces for shadow maps, we need to cull front faces here for corectness
    }
        moc->RenderTriangles( (float*)(vb.data()), ib.data() + offset, numTriangles, /*&mvp.m[0][0]*/nullptr, faceCulling, MaskedOcclusionCulling::CLIP_PLANE_ALL, layout, ortho );
}

void WriteBMP( const unsigned char* data, int w, int h, const char* path )
{
    short header[] = { 0x4D42, 0, 0, 0, 0, 26, 0, 12, 0, (short)w, (short)h, 1, 24 };
    FILE* f = fopen( path, "wb" );
    fwrite( header, 1, sizeof( header ), f );
#if USE_D3D == 1
    // Flip image because Y axis of Direct3D points in the opposite direction of bmp. If the library 
    // is configured for OpenGL (USE_D3D 0) then the Y axes would match and this wouldn't be required.
    for ( int y = 0; y < h; ++y )
        fwrite( &data[(h - y - 1) * w * 3], 1, w * 3, f );
#else
    fwrite( data, 1, w * h * 3, f );
#endif
    fclose( f );
}

void TonemapDepth( std::vector<float> depth, unsigned char* image, int w, int h, float minW, float maxW )
{
    // Tonemap depth values
    for ( int i = 0; i < w * h; ++i ) {
        int intensity = 0;
        if ( depth[i] > 0 )
            intensity = (unsigned char)(223.0 * (depth[i] - minW) / (maxW - minW) + 32.0);

        image[i] = intensity;
    }
}



D3D11Texture OcclusionCulling::GetVisualizationTexture()
{
    unsigned width;
    unsigned height;
    moc->GetResolution( width, height );

    std::vector<float>              tempMainBufer;
    std::vector<unsigned char>      tonemappedPixelZBuffer;
    tempMainBufer.resize(           width * height );
    tonemappedPixelZBuffer.resize(  width * height );

    moc->ComputePixelDepthBuffer( tempMainBufer.data(), false );
    float minW = FLT_MAX, maxW = 0.0f;
    float actualMinW = FLT_MAX;
    for ( unsigned i = 0; i < (width * height); ++i ) {
        if ( tempMainBufer[i] > 0.0f ) {
            minW = std::min( minW, tempMainBufer[i] );
            maxW = std::max( maxW, tempMainBufer[i] );
        } else if ( tempMainBufer[i] > -1.f ) {
            actualMinW = fminf( actualMinW, tempMainBufer[i] );
        }
    }
    
    tonemappedPixelZBuffer.resize( width * height );
    TonemapDepth( tempMainBufer, tonemappedPixelZBuffer.data(), width, height, minW, maxW );
    
    D3D11Texture texture;
    texture.Init( INT2( width, height ), D3D11Texture::ETextureFormat::TF_R8 );
    texture.UpdateData( tonemappedPixelZBuffer.data() );
    return texture;
}

void OcclusionCulling::TransformVertices( const std::vector<float4>& vbIn, std::vector<float4>& vbOut )
{
    MaskedOcclusionCulling::TransformVertices( &viewProj4x4.m[0][0], (float*)vbIn.data(), (float*)vbOut.data(), vbIn.size(), MaskedOcclusionCulling::VertexLayout( 16, 4, 8 ) );
}

OcclusionCulling::Frustum::Frustum( XMMATRIX viewProj )
{
    const XMMATRIX viewProjTransposed = XMMatrixTranspose( viewProj );

    auto normalizePlaneNormalDistance = [] ( __m128 vec ) {
        __m128 vecW0 = vec;
        vecW0.m128_f32[3] = 0;
        float length = sqrtf( dotm128( vecW0, vecW0 ) );
        return _mm_div_ps( vec, _mm_set_ps1( length ) );
    };

    enum Planes
    {
        Left = 0,
        Right,
        Bottom,
        Top,
        Far,
        Near,
    };

    this->planes[Left]   = normalizePlaneNormalDistance( _mm_add_ps( viewProjTransposed.r[3], viewProjTransposed.r[0] ) );
    this->planes[Right]  = normalizePlaneNormalDistance( _mm_sub_ps( viewProjTransposed.r[3], viewProjTransposed.r[0] ) );
    this->planes[Bottom] = normalizePlaneNormalDistance( _mm_add_ps( viewProjTransposed.r[3], viewProjTransposed.r[1] ) );
    this->planes[Top]    = normalizePlaneNormalDistance( _mm_sub_ps( viewProjTransposed.r[3], viewProjTransposed.r[1] ) );
    this->planes[Near]   = normalizePlaneNormalDistance( viewProjTransposed.r[2] );
    this->planes[Far]    = normalizePlaneNormalDistance( _mm_sub_ps( viewProjTransposed.r[3], viewProjTransposed.r[2] ) );

    auto IntersectPlanes = [this]( Planes a, Planes b, Planes c ) {
        XMMATRIX matrix;
        matrix.r[0] = this->planes[a];
        matrix.r[1] = this->planes[b];
        matrix.r[2] = this->planes[c];
        matrix.r[3] = _mm_set_ps( 1, 0, 0, 0 );
        matrix.r[0].m128_f32[3] = 0;
        matrix.r[1].m128_f32[3] = 0;
        matrix.r[2].m128_f32[3] = 0;

        matrix = XMMatrixTranspose( matrix );

        __m128 d = { -this->planes[a].m128_f32[3],
                     -this->planes[b].m128_f32[3],
                     -this->planes[c].m128_f32[3], 0 };
        XMMATRIX matrixInv = XMMatrixInverse( nullptr, matrix );
        return XMVector3Transform( d, matrixInv );
    };

    __m128 frustumPoints[8];
    frustumPoints[0] = IntersectPlanes( Left, Bottom, Near );
    frustumPoints[1] = IntersectPlanes( Left, Top, Near );
    frustumPoints[2] = IntersectPlanes( Right, Bottom, Near );
    frustumPoints[3] = IntersectPlanes( Right, Top, Near );
    frustumPoints[4] = IntersectPlanes( Left, Bottom, Far );
    frustumPoints[5] = IntersectPlanes( Left, Top, Far );
    frustumPoints[6] = IntersectPlanes( Right, Bottom, Far );
    frustumPoints[7] = IntersectPlanes( Right, Top, Far );

    __m128 frustumPointsMin = _mm_set_ps1(  FLT_MAX );
    __m128 frustumPointsMax = _mm_set_ps1( -FLT_MAX );

    for ( int i = 0; i < 8; i++ ) {
        frustumPointsMin = _mm_min_ps( frustumPointsMin, frustumPoints[i] );
        frustumPointsMax = _mm_max_ps( frustumPointsMax, frustumPoints[i] );  
    }

    this->frustumPointsMin = frustumPointsMin;
    this->frustumpointsMax = frustumPointsMax;

    for ( int i = 0; i < 6; i++ ) { 
        this->frustumPlanesMaskGreaterThanZero[i]   = _mm_cmpgt_ps( planes[i], _mm_setzero_ps() );
        this->frustumPlanesMaskLessThanEqualZero[i] = _mm_cmple_ps( planes[i], _mm_setzero_ps() );
    }
}

bool OcclusionCulling::Frustum::IsInFrustum( __m128 min, __m128 max ) const
{
    bool inFrustum = true;
    for ( int i = 0; i < 6; i++ ) { // kmarecki: near plane test for sun is useless, as it by design won't cull anything, but I don't find it worth the hastle
        __m128 resGreater = _mm_and_ps( max, frustumPlanesMaskGreaterThanZero[i] );
        __m128 resSmaller = _mm_and_ps( min, frustumPlanesMaskLessThanEqualZero[i] );

        __m128 res = _mm_or_ps( resGreater, resSmaller );
        const float dotProduct = dotm128( planes[i], res );
        if ( dotProduct < 0 ) {
            inFrustum = false;
        }
    }

    __m128 maskBigger = _mm_cmpgt_ps( frustumPointsMin, max );
    __m128 maskSmaller = _mm_cmplt_ps( frustumpointsMax, min );
    __m128 maskMerged = _mm_or_ps( maskBigger, maskSmaller );
    int movemask = _mm_movemask_ps( maskMerged );
    // either of X, Y or Z has to pass, W ignored
    if ( movemask & 0x7 ) {
        inFrustum = false;
    }

    return inFrustum;
}


bool OcclusionCulling::Frustum::IsInFrustum( zTBBox3D bb ) const
{
    __m128 min = _mm_set_ps( 1, bb.Min.z, bb.Min.y, bb.Min.x );
    __m128 max = _mm_set_ps( 1, bb.Max.z, bb.Max.y, bb.Max.x );
    return IsInFrustum( min, max );
}

