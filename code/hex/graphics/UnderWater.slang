#include "FramePass.slangh"

struct UnderWaterParams
{
    float3 absorptionCoeff;
    float waterLevel;

    float3 scatteringCoeff;
    float phaseG;

    float3 diffuseAttenuation;
    float causticsFocusDepth;

    float3 sunIrradiance;
    float causticsStrength;

    float3 skyRadiance;
    float waveSteepness;

    float3 sunDir;
    float maxRayDist;

    float3 up;
    uint _pad0;
};

ConstantBuffer<UnderWaterParams> underWaterParams;
Texture2D<float4> srcTexture;
Texture2D<float> depthTexture;
SamplerState srcSampler;
Texture2D<float> causticsTexture;
SamplerState causticsSampler;
RWTexture2D<float4> outputImage;

[shader("compute")]
[numthreads(8, 8, 1)]
void computeMain(
    uint3 dtid : SV_DispatchThreadID,
    uniform FrameConstants frameConstants
)
{
    if (dtid.x >= frameConstants.size.x || dtid.y >= frameConstants.size.y)
    {
        return;
    }

    outputImage[dtid.xy] = srcTexture.Load(int3(dtid.xy, 0));
}
