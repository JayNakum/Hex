#pragma once

#include "PassCore.h"

#include "Mesh.h"

namespace graphics
{
    class HairPassData : public PassData
    {
    public:
        static constexpr uint32_t IMAGE_WIDTH = 1920;
        static constexpr uint32_t IMAGE_HEIGHT = 1080;
        static constexpr VkFormat SCENE_COLOR_FORMAT = VK_FORMAT_R8G8B8A8_UNORM;
        static constexpr VkFormat SCENE_DEPTH_FORMAT = VK_FORMAT_D32_SFLOAT;

        enum class DebugMode : uint32_t
        {
            Flat,
            UV,
            Tangent,
            Normal,
            Face,
            FlowAlpha,
            FlowDirection,
            Roughness,
            HairNormal,
        };

        enum class AlphaMode : uint32_t
        {
            Off,
            Cutoff,
            Dither,
        };

        struct Params
        {
            mat4f model;
            mat4f normalMatrix;
            float baseColor[4];
            uint32_t debugMode;
            float strandCount;
            float lengthJitter;
            float tipSoftness;
            uint32_t alphaMode;
            float alphaCutoff;
            float dithering;
            uint32_t temporalDither;
            float hairColor2[4];
            float flowAmount;
            float normalBulge;
            float depthIntensity;
            uint32_t exportDepth;
            uint32_t hairBall;
            float ballRadius;
            float ballCardScale;
            float ballLengthJitter;
            float ballSpinSpeed;
            uint32_t _pad0 = 0;
            uint32_t _pad1 = 0;
            uint32_t _pad2 = 0;
        };
        static_assert(sizeof(Params) == 240, "HairParams must match the byte layout in Hair.slang");

        HairPassData();

        Params getParams() const;
        uint32_t getInstanceCount() const { return mInstanceCount; }

        void imGUIRender() override;
        void reset() override;

    private:
        void setupCamera();

        vec3f mMeshPosition;
        vec3f mMeshRotationDegrees;
        vec3f mMeshScale;

        uint32_t mInstanceCount;

        Params mParams;
    };

    class ResourceManager;

    class HairPass : public RenderPass
    {
    public:
        HairPass(const Device& device, ResourceManager& resourceManager);

        void addRenderObject(const RenderObject& renderObject);

        bool needsCopyDataToGPU() const override;
        void copyDataToGPU(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager) override;
        void freeGPUUploadData(ResourceManager& resourceManager) override;
        void preRender(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager, FrameConstants frame) override;
        void render(CommandContext& context, const ResourceManager& resourceManager, FrameConstants frame) override;
        void postRender(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager, FrameConstants frame) override;

    private:
        struct HairMesh
        {
            enum class State
            {
                PendingCopy,
                PendingAcquire,
                Ready,
            };

            std::string name;
            const MeshData* meshData = nullptr;
            uint64_t vertexByteSize = 0;
            uint64_t indexByteSize = 0;
            uint32_t indexCount = 0;
            State state = State::PendingCopy;
        };

        void createFrameResources(const uint32_t frameIndex, ResourceManager& resourceManager);

    private:
        static ResourceTable::Layout buildResourceTableLayout();
        static Pipeline buildPipeline(const Device& device, const ShaderInput& shaderInput);
        static VkDescriptorSetLayout createResourceTables(ResourceManager& resourceManager);
        static std::vector<VkPushConstantRange> buildPushConstantRanges();

    private:
        HairPassData mPassData;

        ShaderInput mShaderInput;
        Pipeline mPipeline;

        std::array<bool, FRAMES_IN_FLIGHT> mParamsAcquirePending;

        std::vector<HairMesh> mMeshes;
    };
}
