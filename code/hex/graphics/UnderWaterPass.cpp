#include "UnderWaterPass.h"

#include "ImGUI.h"

#include "vulkan/Device.h"
#include "vulkan/utility.h"

#include "vulkan/CommandContext.h"

#include "ResourceManager.h"

namespace graphics
{
    UnderWaterPassData::UnderWaterPassData()
        : mParams{}
        , mCausticsPixels(static_cast<size_t>(CAUSTICS_RESOLUTION) * CAUSTICS_RESOLUTION, 0)
    {
    }

    void UnderWaterPassData::imGUIRender()
    {
        ImGui::Begin("Under Water Pass Data");

        imGUICommonParams();

        if (ImGui::CollapsingHeader("Medium", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloat3("Absorption (1/m)", mParams.absorptionCoeff, 0.002f, 0.0f, 5.0f, "%.4f");
            ImGui::DragFloat3("Scattering (1/m)", mParams.scatteringCoeff, 0.002f, 0.0f, 5.0f, "%.4f");
            ImGui::DragFloat3("Diffuse Attenuation Kd (1/m)", mParams.diffuseAttenuation, 0.002f, 0.0f, 5.0f, "%.4f");
            ImGui::SliderFloat("Phase Anisotropy g", &mParams.phaseG, 0.0f, 0.99f);
            ImGui::DragFloat("Max Ray Dist (m)", &mParams.maxRayDist, 0.5f, 1.0f, 500.0f);
        }

        if (ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloat3("Sun Irradiance", mParams.sunIrradiance, 0.05f, 0.0f, 100.0f);
            ImGui::DragFloat3("Sun Dir (travel direction)", mParams.sunDir, 0.01f, -1.0f, 1.0f);
            ImGui::DragFloat3("Sky Radiance", mParams.skyRadiance, 0.01f, 0.0f, 10.0f);
        }

        if (ImGui::CollapsingHeader("Surface", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloat3("Up Axis", mParams.up, 0.01f, -1.0f, 1.0f);
            ImGui::DragFloat("Water Level (along Up)", &mParams.waterLevel, 0.05f);
            ImGui::DragFloat("Wave Steepness", &mParams.waveSteepness, 0.005f, 0.0f, 1.0f);
            ImGui::SliderFloat("Caustics Strength", &mParams.causticsStrength, 0.0f, 1.0f);
            ImGui::DragFloat("Caustics Focus Depth (m)", &mParams.causticsFocusDepth, 0.1f, 0.1f, 100.0f);
        }

        imGUISave();

        ImGui::End();
    }

    void UnderWaterPassData::reset()
    {
        mParams = Params{};
    }

    ResourceTable::Layout UnderWaterPass::buildResourceTableLayout(ResourceManager& resourceManager)
    {
        const VkSampler vkSamplerLinearClamp = resourceManager.getSampler("Sampler_LinearClamp");
        const VkSampler vkSamplerLinearWrap = resourceManager.getSampler("Sampler_LinearWrap");

        ResourceTable::Layout layout{};
        layout.vkShaderStageFlagsVisibility = VK_SHADER_STAGE_COMPUTE_BIT;
        layout.ranges = {
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1 },
            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1 },
            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1 },
            { VK_DESCRIPTOR_TYPE_SAMPLER, 1, vkSamplerLinearClamp },
            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1 },
            { VK_DESCRIPTOR_TYPE_SAMPLER, 1, vkSamplerLinearWrap },
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1 }
        };
        return layout;
    }

    std::vector<VkPushConstantRange> UnderWaterPass::buildPushConstantRanges()
    {
        VkPushConstantRange range{};
        range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        range.offset = 0;
        range.size = sizeof(FrameConstants);
        return { range };
    }

    Pipeline UnderWaterPass::buildPipeline(const Device& device, const ShaderInput& shaderInput)
    {
        const VkShaderModule vkShaderModule = createShaderModule(device, "Shaders/UnderWater.spv");

        Pipeline::ComputeCreateInfo createInfo{};
        createInfo.vkShaderModule = vkShaderModule;
        createInfo.entryPoint = "computeMain";
        createInfo.vkPipelineLayout = shaderInput.getPipelineLayout(device);

        Pipeline pipeline{ device, createInfo };

        vkDestroyShaderModule(device.get(), vkShaderModule, nullptr);
        return pipeline;
    }

    VkDescriptorSetLayout UnderWaterPass::createResourceTables(ResourceManager& resourceManager)
    {
        VkDescriptorSetLayout vkDescriptorSetLayout = VK_NULL_HANDLE;
        for (uint32_t frameIndex = 0; frameIndex < FRAMES_IN_FLIGHT; ++frameIndex)
        {
            const ResourceTable& resourceTable = resourceManager.createResourceTable(frameResourceID("ResourceTable_UnderWater_DispatchPass", frameIndex), buildResourceTableLayout(resourceManager));
            vkDescriptorSetLayout = resourceTable.getDescriptorSetLayout();
        }
        return vkDescriptorSetLayout;
    }

    UnderWaterPass::UnderWaterPass(const Device& device, ResourceManager& resourceManager)
        : mPassData{}
        , mShaderInput{ ShaderInput::CreateInfo{ { createResourceTables(resourceManager) }, buildPushConstantRanges() } }
        , mPipeline{ buildPipeline(device, mShaderInput) }
        , mParamsAcquirePending{}
        , mCausticsAcquirePending{ false }
    {
        createCausticsResources(resourceManager);

        for (uint32_t frameIndex = 0; frameIndex < FRAMES_IN_FLIGHT; ++frameIndex)
        {
            createFrameResources(frameIndex, resourceManager);
        }
    }

    void UnderWaterPass::createCausticsResources(ResourceManager& resourceManager)
    {
        resourceManager.createRenderTexture(
            "SR_Caustics_UnderWater_DispatchPass",
            UnderWaterPassData::CAUSTICS_RESOLUTION, UnderWaterPassData::CAUSTICS_RESOLUTION,
            UnderWaterPassData::CAUSTICS_FORMAT,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            MemoryHeap::ResourceCategory::TextureData);

        resourceManager.createImageView("SR_Caustics_UnderWater_DispatchPass", ResourceManager::ImageViewCreateInfo{}, "SR_Caustics_UnderWater_DispatchPass");

        resourceManager.createBuffer(
            "Uploader_SR_Caustics_UnderWater_DispatchPass",
            ResourceManager::BufferCreateInfo{ static_cast<uint64_t>(UnderWaterPassData::CAUSTICS_RESOLUTION) * UnderWaterPassData::CAUSTICS_RESOLUTION * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_SRC_BIT },
            MemoryHeap::ResourceCategory::UploadData);
    }

    void UnderWaterPass::createFrameResources(const uint32_t frameIndex, ResourceManager& resourceManager)
    {
        const std::string sourceName = frameResourceID("UA_SceneColor_RayTracing_DispatchPass", frameIndex);
        const std::string outputName = frameResourceID("UA_SceneColor_UnderWater_DispatchPass", frameIndex);

        const VkExtent2D vkExtent2D = resourceManager.getExtent(sourceName);

        resourceManager.createImageView(sourceName, ResourceManager::ImageViewCreateInfo{}, frameResourceID("SR_SceneColor_UnderWater_DispatchPass", frameIndex));
        resourceManager.createImageView(frameResourceID("UA_SceneDepth_RayTracing_DispatchPass", frameIndex), ResourceManager::ImageViewCreateInfo{}, frameResourceID("SR_SceneDepth_UnderWater_DispatchPass", frameIndex));

        resourceManager.createRenderTexture(
            outputName,
            vkExtent2D.width, vkExtent2D.height,
            UnderWaterPassData::SCENE_COLOR_FORMAT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            MemoryHeap::ResourceCategory::RenderTargetData);

        resourceManager.createImageView(outputName, ResourceManager::ImageViewCreateInfo{}, outputName);

        resourceManager.createBuffer(
            frameResourceID("CB_UnderWaterParams_UnderWater_DispatchPass", frameIndex),
            ResourceManager::BufferCreateInfo{ sizeof(UnderWaterPassData::Params), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT },
            MemoryHeap::ResourceCategory::ConstantsData);

        resourceManager.createBuffer(
            frameResourceID("Uploader_CB_UnderWaterParams_UnderWater_DispatchPass", frameIndex),
            ResourceManager::BufferCreateInfo{ sizeof(UnderWaterPassData::Params), VK_BUFFER_USAGE_TRANSFER_SRC_BIT },
            MemoryHeap::ResourceCategory::UploadData);
    }

    bool UnderWaterPass::needsCopyDataToGPU() const
    {
        return mPassData.getIsDirty();
    }

    void UnderWaterPass::copyDataToGPU(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager)
    {
        mPassData.setIsDirty(false);

        const UnderWaterPassData::Params& params = mPassData.getParams();

        for (uint32_t frameIndex = 0; frameIndex < FRAMES_IN_FLIGHT; ++frameIndex)
        {
            const std::string uploaderName = frameResourceID("Uploader_CB_UnderWaterParams_UnderWater_DispatchPass", frameIndex);
            const std::string destinationName = frameResourceID("CB_UnderWaterParams_UnderWater_DispatchPass", frameIndex);

            resourceManager.writeBuffer(uploaderName, &params, sizeof(params));
            context.copyBuffer(resourceManager.getBuffer(uploaderName), resourceManager.getBuffer(destinationName), sizeof(params));

            context.transitionBarrier(resourceManager.getBuffer(destinationName), ResourceStates::CopyDest, ResourceStates::ConstantBufferRead, queueFamilies.copy, queueFamilies.compute, sizeof(UnderWaterPassData::Params));
            mParamsAcquirePending[frameIndex] = true;
        }

        const std::vector<uint16_t>& causticsPixels = mPassData.getCausticsPixels();

        const VkImage& vkImageCaustics = resourceManager.getImage("SR_Caustics_UnderWater_DispatchPass");
        resourceManager.writeBuffer("Uploader_SR_Caustics_UnderWater_DispatchPass", causticsPixels.data(), causticsPixels.size() * sizeof(uint16_t));

        context.transitionBarrier(vkImageCaustics, ResourceStates::Undefined, ResourceStates::CopyDest);
        context.copyBufferToImage(resourceManager.getBuffer("Uploader_SR_Caustics_UnderWater_DispatchPass"), vkImageCaustics, UnderWaterPassData::CAUSTICS_RESOLUTION, UnderWaterPassData::CAUSTICS_RESOLUTION);
        context.transitionBarrier(vkImageCaustics, ResourceStates::CopyDest, ResourceStates::ComputeShaderResource, VK_IMAGE_ASPECT_COLOR_BIT, queueFamilies.copy, queueFamilies.compute);
        mCausticsAcquirePending = true;
    }

    void UnderWaterPass::freeGPUUploadData(ResourceManager& resourceManager)
    {
        for (uint32_t frameIndex = 0; frameIndex < FRAMES_IN_FLIGHT; ++frameIndex)
        {
            resourceManager.releaseBuffer(frameResourceID("Uploader_CB_UnderWaterParams_UnderWater_DispatchPass", frameIndex));
        }

        resourceManager.releaseBuffer("Uploader_SR_Caustics_UnderWater_DispatchPass");
    }

    void UnderWaterPass::preDispatch(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager, FrameConstants frame)
    {
        const VkImage vkImageSceneColor = resourceManager.getImage(frameResourceID("UA_SceneColor_UnderWater_DispatchPass", frame.index));
        context.transitionBarrier(vkImageSceneColor, ResourceStates::PixelShaderResource, ResourceStates::UnorderedAccess, VK_IMAGE_ASPECT_COLOR_BIT, queueFamilies.graphics, queueFamilies.compute);

        if (mParamsAcquirePending[frame.index])
        {
            const std::string destinationName = frameResourceID("CB_UnderWaterParams_UnderWater_DispatchPass", frame.index);
            context.transitionBarrier(resourceManager.getBuffer(destinationName), ResourceStates::CopyDest, ResourceStates::ConstantBufferRead, queueFamilies.copy, queueFamilies.compute, sizeof(UnderWaterPassData::Params));
            mParamsAcquirePending[frame.index] = false;
        }

        if (mCausticsAcquirePending)
        {
            const VkImage& vkImageCaustics = resourceManager.getImage("SR_Caustics_UnderWater_DispatchPass");
            context.transitionBarrier(vkImageCaustics, ResourceStates::CopyDest, ResourceStates::ComputeShaderResource, VK_IMAGE_ASPECT_COLOR_BIT, queueFamilies.copy, queueFamilies.compute);
            mCausticsAcquirePending = false;
        }
    }

    void UnderWaterPass::dispatch(CommandContext& context, const ResourceManager& resourceManager, FrameConstants frame)
    {
        const std::string sourceName1 = frameResourceID("UA_SceneColor_RayTracing_DispatchPass", frame.index);
        const std::string sourceName2 = frameResourceID("UA_SceneDepth_RayTracing_DispatchPass", frame.index);
        const std::string outputName = frameResourceID("UA_SceneColor_UnderWater_DispatchPass", frame.index);

        const VkImageView vkImageViewSource = resourceManager.getImageView(sourceName1, frameResourceID("SR_SceneColor_UnderWater_DispatchPass", frame.index));
        const VkImageView vkImageViewDepth = resourceManager.getImageView(sourceName2, frameResourceID("SR_SceneDepth_UnderWater_DispatchPass", frame.index));
        const VkImageView vkImageViewCaustics = resourceManager.getImageView("SR_Caustics_UnderWater_DispatchPass");
        const VkImageView vkImageViewTarget = resourceManager.getImageView(outputName);
        const VkExtent2D vkExtent2D = resourceManager.getExtent(outputName);

        const std::string paramsBufferName = frameResourceID("CB_UnderWaterParams_UnderWater_DispatchPass", frame.index);

        ResourceTable& resourceTable = resourceManager.getResourceTable(frameResourceID("ResourceTable_UnderWater_DispatchPass", frame.index));
        resourceTable.setResource(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, resourceManager.getBuffer(paramsBufferName));
        resourceTable.setResource(1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, vkImageViewSource, ResourceStates::ComputeShaderResource);
        resourceTable.setResource(2, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, vkImageViewDepth, ResourceStates::ComputeShaderResource);
        resourceTable.setResource(4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, vkImageViewCaustics, ResourceStates::ComputeShaderResource);
        resourceTable.setResource(6, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, vkImageViewTarget, ResourceStates::UnorderedAccess);

        context.bindPipeline(mPipeline);

        frame.width = vkExtent2D.width;
        frame.height = vkExtent2D.height;
        mShaderInput.setConstants(0, &frame, sizeof(frame));
        mShaderInput.setResourceTable(0, resourceTable);
        mShaderInput.finalize(context);

        context.dispatch2D(vkExtent2D.width, vkExtent2D.height, 8, 8);
    }

    void UnderWaterPass::postDispatch(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager, FrameConstants frame)
    {
        const VkImage vkImageSceneColor = resourceManager.getImage(frameResourceID("UA_SceneColor_UnderWater_DispatchPass", frame.index));
        context.transitionBarrier(vkImageSceneColor, ResourceStates::UnorderedAccess, ResourceStates::PixelShaderResource, VK_IMAGE_ASPECT_COLOR_BIT, queueFamilies.compute, queueFamilies.graphics);
    }
}
