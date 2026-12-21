#include "FramePass.slangh"

static const uint HAIR_DEBUG_FLAT = 0;
static const uint HAIR_DEBUG_UV = 1;
static const uint HAIR_DEBUG_TANGENT = 2;
static const uint HAIR_DEBUG_NORMAL = 3;
static const uint HAIR_DEBUG_FACE = 4;
static const uint HAIR_DEBUG_FLOW_ALPHA = 5;
static const uint HAIR_DEBUG_FLOW_DIRECTION = 6;
static const uint HAIR_DEBUG_ROUGHNESS = 7;
static const uint HAIR_DEBUG_HAIR_NORMAL = 8;
static const uint HAIR_DEBUG_DEPTH = 9;

static const uint HAIR_ALPHA_OFF = 0;
static const uint HAIR_ALPHA_CUTOFF = 1;
static const uint HAIR_ALPHA_DITHER = 2;

struct HairParams
{
    float4x4 model;
    float4x4 normalMatrix;
    float4 baseColor;
    uint debugMode;
    float strandCount;
    float lengthJitter;
    float tipSoftness;
    uint alphaMode;
    float alphaCutoff;
    float dithering;
    uint temporalDither;
    float4 hairColor2;
    float flowAmount;
    float normalBulge;
    float depthIntensity;
    uint exportDepth;
    uint hairBall;
    float ballRadius;
    float ballCardScale;
    float ballLengthJitter;
    float ballSpinSpeed;
    const uint _pad0;
    const uint _pad1;
    const uint _pad2;
};

ConstantBuffer<PassConstants> passConstants;
ConstantBuffer<HairParams> hairParams;

struct HairVertexInput
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float3 tangent : TANGENT;
    float2 uv : TEXCOORD0;
};

struct HairVaryings
{
    float4 sv_position : SV_Position;
    float3 worldNormal : NORMAL;
    float3 worldTangent : TANGENT;
    float2 uv : TEXCOORD0;
    nointerpolation uint instanceId : TEXCOORD1;
};

float hash11(in const float n)
{
    return frac(sin(n * 12.9898) * 43758.5453);
}

struct BallFrame
{
    float3 right;
    float3 up;
    float3 tip;
    float lengthScale;
};

BallFrame computeBallFrame(in const uint instanceId)
{
    const float id = float(instanceId);
    const float y = hash11(id * 3.1f + 1.0f) * 2.0f - 1.0f;
    const float phi = hash11(id * 5.7f + 2.0f) * 6.2831853f;
    const float r = sqrt(saturate(1.0f - y * y));

    BallFrame frame;
    frame.tip = float3(r * cos(phi), y, r * sin(phi));

    const float3 helper = abs(frame.tip.y) > 0.99f ? float3(1.0f, 0.0f, 0.0f) : float3(0.0f, 1.0f, 0.0f);
    const float3 right0 = normalize(cross(helper, frame.tip));
    const float3 up0 = cross(frame.tip, right0);

    const float roll = hash11(id * 7.3f + 3.0f) * 6.2831853f;
    const float c = cos(roll);
    const float s = sin(roll);
    frame.right = right0 * c + up0 * s;
    frame.up = up0 * c - right0 * s;
    frame.lengthScale = 1.0f - hash11(id * 11.3f + 4.0f) * hairParams.ballLengthJitter;
    return frame;
}

float3 ballDirection(in const BallFrame frame, in const float3 v)
{
    return -frame.right * v.x + frame.up * v.y - frame.tip * v.z;
}

float3 rotateY(in const float3 v, in const float angle)
{
    const float c = cos(angle);
    const float s = sin(angle);
    return float3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z);
}

[shader("vertex")]
HairVaryings vertMain(HairVertexInput input, uint instanceId : SV_InstanceID, uniform FrameConstants frameConstants)
{
    HairVaryings output;

    float3 localPosition = input.position;
    float3 localNormal = input.normal;
    float3 localTangent = input.tangent;

    if (hairParams.hairBall != 0u)
    {
        const BallFrame frame = computeBallFrame(instanceId);
        const float3 q = (input.position - float3(0.0f, 0.0f, 1.0f)) * float3(1.0f, 1.0f, frame.lengthScale) * hairParams.ballCardScale;
        localPosition = ballDirection(frame, q) + frame.tip * hairParams.ballRadius;
        localNormal = ballDirection(frame, input.normal);
        localTangent = ballDirection(frame, input.tangent);

        const float spin = frameConstants.totalTime * radians(hairParams.ballSpinSpeed);
        localPosition = rotateY(localPosition, spin);
        localNormal = rotateY(localNormal, spin);
        localTangent = rotateY(localTangent, spin);
    }

    float4 worldPosition = mul(float4(localPosition, 1.0), hairParams.model);

    float4 clipPosition = mul(worldPosition, passConstants.viewProjection);
    clipPosition.y = -clipPosition.y;

    output.sv_position = clipPosition;
    output.worldNormal = normalize(mul(float4(localNormal, 0.0), hairParams.normalMatrix).xyz);
    output.worldTangent = normalize(mul(float4(localTangent, 0.0), hairParams.model).xyz);
    output.uv = input.uv;
    output.instanceId = instanceId;
    return output;
}

///////////////////////////////////////////////////////////////////////////////////////////////////

float4 proceduralHairFlow(in const float2 uv)
{
    // float4 FlowMap_1_sample = SampleBiasWithGradientAdjustFactors(FlowMap_1, c.m_UV0, Offset_5);
    // float4 CHRHairCombine_17_hairFlow = FlowMap_1_sample;

    const float strandCoordinate = uv.x * hairParams.strandCount;
    const float strandId = floor(strandCoordinate);
    const float acrossStrand = frac(strandCoordinate);

    const float strandLength = 1.0f - hash11(strandId) * hairParams.lengthJitter;
    const float alongStrand = saturate(uv.y / strandLength);

    const float profile = 1.0f - abs(acrossStrand * 2.0f - 1.0f);
    const float alpha = smoothstep(alongStrand, alongStrand + hairParams.tipSoftness, profile);

    const float2 strandDirection = float2(0.0f, 1.0f);
    const float roughness = 0.5f;

    return float4(strandDirection * 0.5f + 0.5f, roughness, alpha);
}

float4 proceduralHairNormal(in const float2 uv)
{
    const float strandCoordinate = uv.x * hairParams.strandCount;
    const float acrossStrand = frac(strandCoordinate) * 2.0f - 1.0f;

    const float2 normalXY = float2(acrossStrand * hairParams.normalBulge, 0.0f);

    const float roughnessMultiplier = 1.0f;
    const float colorBlend = saturate(uv.y);

    return float4(normalXY * 0.5f + 0.5f, roughnessMultiplier, colorBlend);
}

float3 computeHairNormalWorld(in const HairVaryings input, in const float4 hairNormalSample)
{
    // hairNormal.xy = hairNormal.xy * 2 - 1;
    // hairNormal.z = sqrt(saturate(1.0f - (hairNormal.x * hairNormal.x + hairNormal.y * hairNormal.y)));
    float3 hairNormalTS;
    hairNormalTS.xy = hairNormalSample.xy * 2.0f - 1.0f;
    hairNormalTS.z = sqrt(saturate(1.0f - dot(hairNormalTS.xy, hairNormalTS.xy)));

    const float3 N = normalize(input.worldNormal);
    const float3 T = normalize(input.worldTangent);
    const float3 B = cross(N, T);

    // float3x3 inverseTangentSpaceMatrix = float3x3(inverseTangentAxisI.xyz, inverseTangentAxisJ.xyz, inverseTangentAxisK.xyz);
    // float3 hairNormal_WS = mul(hairNormal.xyz, inverseTangentSpaceMatrix);
    const float3 hairNormalWS = T * hairNormalTS.x + B * hairNormalTS.y + N * hairNormalTS.z;

    // float3 hairNormal_VS = mul(float4(hairNormal_WS, 0), g_WorldToView).xyz;
    float3 hairNormalVS = mul(float4(hairNormalWS, 0.0f), passConstants.view).xyz;
    hairNormalVS.z = -abs(hairNormalVS.z);
    return normalize(mul(float4(hairNormalVS, 0.0f), passConstants.invView).xyz);
}

// alphaThreshold[16]
static const float k_alphaThreshold[16] =
{
    15, 6, 11, 1,
    11, 1, 15, 6,
    1, 15, 6, 11,
    6, 11, 1, 15
};

float computeAlphaThreshold(in const float4 screenPosition, in const FrameConstants frameConstants)
{
    if (hairParams.alphaMode == HAIR_ALPHA_CUTOFF)
    {
        return hairParams.alphaCutoff;
    }

    if (hairParams.alphaMode == HAIR_ALPHA_DITHER)
    {
        // uint2 spos = ((uint2)(screenPos.xy + float2(frame, 0))) & 0x3; frame comes in step 3.
        // threshold = table[spos.x + spos.y * 4] * saturate(dithering * dLODMult) / 18;

        const float frame = float((frameConstants.frameNumber.x * hairParams.temporalDither) % 20u);
        const uint2 spos = uint2(screenPosition.xy + float2(frame, 0.0f)) & 3u;
        return k_alphaThreshold[spos.x + spos.y * 4u] * saturate(hairParams.dithering) / 18.0f;
    }

    return 0.0f;
}

float viewDepthFromClipDepth(in const float clipDepth)
{
    const float n = passConstants.nearZ;
    const float f = passConstants.farZ;
    return n * f / (f - clipDepth * (f - n));
}

float clipDepthFromViewDepth(in const float viewDepth)
{
    const float n = passConstants.nearZ;
    const float f = passConstants.farZ;
    return f * (viewDepth - n) / (viewDepth * (f - n));
}

float proceduralDepthMask(in const float2 uv)
{
    const float strandId = floor(uv.x * hairParams.strandCount);
    return hash11(strandId + 31.0f);
}

float computeExportedDepth(in const float rasterDepth, in const float2 uv)
{
    // depthOut = mask0.g * depthIntensity
    const float depthOffset = proceduralDepthMask(uv) * hairParams.depthIntensity * float(hairParams.exportDepth);

    // float viewDepthWithOffset = GetViewDepthFromClipDepth(In.m_ScreenPosition.z) + max(0, c.m_DepthOffset);
    // float2 clipDepthWithOffset = -viewDepthWithOffset * g_PassProj._m22_m23 + g_PassProj._m32_m33;
    // output.m_Depth = clipDepthWithOffset.x / clipDepthWithOffset.y;

    const float viewDepthWithOffset = viewDepthFromClipDepth(rasterDepth) + max(0.0f, depthOffset);
    return clipDepthFromViewDepth(viewDepthWithOffset);
}

float3 hairDebugColor(in const HairVaryings input, in const bool isFrontFace, in const float4 hairFlow, in const float4 hairNormalSample, in const float3 hairNormalWS)
{
    // hairTangentOut = hairFlow * 2 - 1; hairTangentOut.zw = 0;
    // roughnessOut = (hairFlow.b * flowAmount) * hairNormal.b;
    // alphaOut = hairFlow.a;

    const float2 strandDirectionTS = hairFlow.rg * 2.0f - 1.0f;
    const float roughness = (hairFlow.b * hairParams.flowAmount) * hairNormalSample.b;
    const float alpha = hairFlow.a;

    if (hairParams.debugMode == HAIR_DEBUG_UV)
    {
        return float3(input.uv, 0.0f);
    }

    if (hairParams.debugMode == HAIR_DEBUG_TANGENT)
    {
        return normalize(input.worldTangent) * 0.5f + 0.5f;
    }

    if (hairParams.debugMode == HAIR_DEBUG_NORMAL)
    {
        return normalize(input.worldNormal) * 0.5f + 0.5f;
    }

    if (hairParams.debugMode == HAIR_DEBUG_FACE)
    {
        return isFrontFace ? float3(0.2f, 0.8f, 0.3f) : float3(0.9f, 0.2f, 0.2f);
    }

    if (hairParams.debugMode == HAIR_DEBUG_FLOW_ALPHA)
    {
        return float3(alpha, alpha, alpha);
    }

    if (hairParams.debugMode == HAIR_DEBUG_FLOW_DIRECTION)
    {
        return float3(strandDirectionTS * 0.5f + 0.5f, 0.0f);
    }

    if (hairParams.debugMode == HAIR_DEBUG_ROUGHNESS)
    {
        return float3(roughness, roughness, roughness);
    }

    if (hairParams.debugMode == HAIR_DEBUG_HAIR_NORMAL)
    {
        return hairNormalWS * 0.5f + 0.5f;
    }

    // hairColor = lerp(hairColor1, hairColor2, hairNormal.a)
    return lerp(hairParams.baseColor, hairParams.hairColor2, hairNormalSample.a).rgb;
}

struct HairFragmentOutput
{
    float4 color : SV_Target;
    float depth : SV_DepthGreaterEqual;
};

[shader("fragment")]
HairFragmentOutput fragMain(HairVaryings input, bool isFrontFace : SV_IsFrontFace, uniform FrameConstants frameConstants) : SV_Target
{
    const float4 hairFlow = proceduralHairFlow(input.uv);
    const float4 hairNormalSample = proceduralHairNormal(input.uv);

    // alphaOut = (alphaOut >= threshold);
    if (hairFlow.a < computeAlphaThreshold(input.sv_position, frameConstants))
    {
        discard;
    }

    const float3 hairNormalWS = computeHairNormalWorld(input, hairNormalSample);
    const float exportedDepth = computeExportedDepth(input.sv_position.z, input.uv);

    float3 color = hairDebugColor(input, isFrontFace, hairFlow, hairNormalSample, hairNormalWS);
    if (hairParams.debugMode == HAIR_DEBUG_FLAT)
    {
        color *= 0.6f + 0.4f * hash11(float(input.instanceId));
    }
    if (hairParams.debugMode == HAIR_DEBUG_DEPTH)
    {
        const float movedDistance = viewDepthFromClipDepth(exportedDepth) - viewDepthFromClipDepth(input.sv_position.z);
        const float visualDelta = saturate(movedDistance / max(hairParams.depthIntensity, 0.0001f));
        color = float3(visualDelta, visualDelta, visualDelta);
    }

    HairFragmentOutput output;
    output.color = float4(color, hairParams.baseColor.a);
    output.depth = exportedDepth;
    return output;
}
