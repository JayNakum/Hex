#pragma once

#include "PassCore.h"

namespace graphics
{
    class Device;
    class CommandContext;
}

namespace graphics
{
    class UnderWaterPassData : public PassData
    {
    public:
        static constexpr VkFormat SCENE_COLOR_FORMAT = VK_FORMAT_R8G8B8A8_UNORM;

        static constexpr uint32_t CAUSTICS_RESOLUTION = 1024;
        static constexpr VkFormat CAUSTICS_FORMAT = VK_FORMAT_R16_UNORM;

        struct Params
        {
            float absorptionCoeff[3] = { 0.40f, 0.08f, 0.03f };
            float waterLevel = 3.0f;

            float scatteringCoeff[3] = { 0.09f, 0.10f, 0.12f };
            float phaseG = 0.9f;

            float diffuseAttenuation[3] = { 0.45f, 0.10f, 0.05f };
            float causticsFocusDepth = 8.0f;

            float sunIrradiance[3] = { 9.0f, 8.6f, 8.0f };
            float causticsStrength = 1.0f;

            float skyRadiance[3] = { 0.5f, 0.7f, 1.0f };
            float waveSteepness = 0.08f;

            float sunDir[3] = { 0.2f, -0.7f, 0.7f };
            float maxRayDist = 80.0f;

            float up[3] = { 0.0f, 1.0f, 0.0f };
            uint32_t padding = 0;
        };

        UnderWaterPassData();

        inline const Params& getParams() const { return mParams; }
        inline const std::vector<uint16_t>& getCausticsPixels() const { return mCausticsPixels; }

        void imGUIRender() override;
        void reset() override;

    private:
        Params mParams;
        std::vector<uint16_t> mCausticsPixels;
    };

    class ResourceManager;

    class UnderWaterPass : public DispatchPass
    {
    public:
        UnderWaterPass(const Device& device, ResourceManager& resourceManager);

        bool needsCopyDataToGPU() const override;
        void copyDataToGPU(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager) override;
        void freeGPUUploadData(ResourceManager& resourceManager) override;

        void preDispatch(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager, FrameConstants frame) override;
        void dispatch(CommandContext& context, const ResourceManager& resourceManager, FrameConstants frame) override;
        void postDispatch(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager, FrameConstants frame) override;

    private:
		void createCausticsResources(ResourceManager& resourceManager);
        void createFrameResources(const uint32_t frameIndex, ResourceManager& resourceManager);

    private:
        static ResourceTable::Layout buildResourceTableLayout(ResourceManager& resourceManager);
        static std::vector<VkPushConstantRange> buildPushConstantRanges();
        static Pipeline buildPipeline(const Device& device, const ShaderInput& shaderInput);
        static VkDescriptorSetLayout createResourceTables(ResourceManager& resourceManager);

    private:
        UnderWaterPassData mPassData;

        ShaderInput mShaderInput;
        Pipeline mPipeline;

        std::array<bool, FRAMES_IN_FLIGHT> mParamsAcquirePending;

        bool mCausticsAcquirePending;
    };
}
