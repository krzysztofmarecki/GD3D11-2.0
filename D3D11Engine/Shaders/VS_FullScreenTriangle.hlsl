//--------------------------------------------------------------------------------------
// Input / Output structures
//--------------------------------------------------------------------------------------

struct VS_OUTPUT
{
	float2 vTexcoord		: TEXCOORD0;
	float4 vPosition		: SV_POSITION;
};

//--------------------------------------------------------------------------------------
// Vertex Shader
//--------------------------------------------------------------------------------------
VS_OUTPUT VSMain( uint vertexID : SV_VertexID)
{
	VS_OUTPUT Output;
    
    float2 positions[3] = { float2(-1, -1),
                            float2(3, -1),
                            float2(-1, 3) };
    float2 uvs[3] = {   float2(0, 0),
                        float2(2, 0),
                        float2(0, 2) };
    Output.vPosition = float4(positions[vertexID], 0, 1);
    Output.vTexcoord = uvs[vertexID];
	
	return Output;
}

