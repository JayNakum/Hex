#include "FramePass.slangh"

#include "utility.slangh"
#include "Ray.slangh"
#include "RayCollision.slangh"

struct RayTracingParams
{
    float3 cameraCenter;
    const uint _pad0;

    float3 pixel00Loc;
    const uint _pad1;

    float3 pixelDeltaU;
    const uint _pad2;

    float3 pixelDeltaV;
    const uint _pad3;

    uint32_t randomSeed;
    uint32_t samplesPerPixel;

    const uint _pad5;
    const uint _pad6;
};

static const float RAY_MISS_DISTANCE = 10000.0f;

ConstantBuffer<PassConstants> passConstants;
ConstantBuffer<RayTracingParams> rayTracingParams;
RWTexture2D<float4> albedoImage;
RWTexture2D<float4> normalImage;
RWTexture2D<float> depthImage;

static const uint SPHERE_COUNT = 2;
static const Sphere SCENE_SPHERES[SPHERE_COUNT] = {
    { float3(0.0f, 0.0f, -1.0f), 0.5f },
    { float3(0.0f, -100.5f, -1.0f), 100.0f }
};
bool hit(in const Ray ray, in Interval rayT, out HitRecord hitRecord, inout float2 hitUV)
{
    HitRecord tempRec;
    bool hitAnything = false;

    float closestSoFar = rayT.max;
    [unroll]
    for (uint i = 0; i < SPHERE_COUNT; ++i)
    {
        if (hit(SCENE_SPHERES[i], ray, { rayT.min, closestSoFar }, tempRec))
        {
            hitAnything = true;
            closestSoFar = tempRec.t;
            hitRecord = tempRec;
        }
    }

    return hitAnything;
}

float2 sample_square(inout uint randomNumberState)
{
    return float2(
        random_float(randomNumberState) - 0.5f,
        random_float(randomNumberState) - 0.5f
    );
}

Ray ray_get(in const uint2 pixel, inout uint randomNumberState)
{
    const float2 offset = (rayTracingParams.samplesPerPixel <= 1)
                              ? float2(0.0f, 0.0f)
                              : sample_square(randomNumberState);

    const float3 pixelSample = rayTracingParams.pixel00Loc.xyz 
                             + (float(pixel.x) + offset.x) * rayTracingParams.pixelDeltaU.xyz 
                             + (float(pixel.y) + offset.y) * rayTracingParams.pixelDeltaV.xyz;

    Ray r;
    r.origin = rayTracingParams.cameraCenter.xyz;
    r.direction = pixelSample - r.origin;
    return r;
}

float3 ray_color(in const Ray ray, in const bool didHit, in const HitRecord hitRecord)
{
    if (didHit)
    {
        return hitRecord.normal;
    }

    return sky_radiance(ray.direction);
}

float ray_depth(in const Ray ray, in const bool didHit, in const HitRecord hitRecord)
{
    return didHit ? hitRecord.t * length(ray.direction) : RAY_MISS_DISTANCE;
}

[shader("compute")]
[numthreads(32, 32, 1)]
void computeMain(
    uint3 dtid : SV_DispatchThreadID,
    uint3 gtid : SV_GroupThreadID,
    uint3 gid : SV_GroupID,
    uint idx : SV_GroupIndex,
    uniform FrameConstants frameConstants
)
{
    if (dtid.x >= frameConstants.size.x || dtid.y >= frameConstants.size.y)
    {
        return;
    }

    uint randomNumberState = dtid.x + dtid.y * 65536u;
    randomNumberState ^= rayTracingParams.randomSeed * 2654435761u; // Knuth's multiplicative hash
    pcg_hash(randomNumberState);

    float3 pixelColor = float3(0.0f);
    float pixelDepth = 0.0f;
    [loop]
    for (uint sample = 0; sample < rayTracingParams.samplesPerPixel; ++sample)
    {
        Ray ray = ray_get(dtid.xy, randomNumberState);

        HitRecord hitRecord;
        float2 uv;
        const bool didHit = hit(ray, { 0.0f, INFINITY }, hitRecord, uv);

        pixelColor += ray_color(ray, didHit, hitRecord);
        pixelDepth += ray_depth(ray, didHit, hitRecord);
    }

    const float sampleCount = max(1.0f, float(rayTracingParams.samplesPerPixel));
    pixelColor /= sampleCount;
    pixelDepth /= sampleCount;

    albedoImage[dtid.xy] = float4(saturate(pixelColor), 1.0f);
    depthImage[dtid.xy] = pixelDepth;
}
