#include "HairPass.h"

#include <cmath>
#include <cstddef>

#include "ImGUI.h"

#include "vulkan/Device.h"
#include "vulkan/utility.h"

#include "vulkan/CommandContext.h"

#include "ResourceManager.h"

namespace graphics
{
    namespace
    {
        constexpr float DEGREES_TO_RADIANS = 0.01745329252f;
        constexpr float CAMERA_NEAR_Z = 0.1f;
        constexpr float CAMERA_FAR_Z = 100.0f;
        constexpr float CAMERA_PITCH_DEGREES = 45.0f;
        constexpr float CAMERA_DISTANCE = 3.5f;
        constexpr float CAMERA_FOV_DEGREES = 60.0f;

        std::vector<Pipeline::VertexInputBinding> vertexInputBindings()
        {
            Pipeline::VertexInputBinding binding{};
            binding.binding = 0;
            binding.stride = sizeof(Vertex);
            binding.vkVertexInputRate = VK_VERTEX_INPUT_RATE_VERTEX;
            return { binding };
        }

        std::vector<Pipeline::VertexInputAttribute> vertexInputAttributes()
        {
            return {
                { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, position)) },
                { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, normal)) },
                { 2, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, tangent)) },
                { 3, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, uv)) }
            };
        }

        constexpr const char* DEBUG_MODE_NAMES[] = { "Flat", "UV", "Tangent", "Normal", "Face", "Flow Alpha", "Flow Direction", "Roughness", "Hair Normal", "Depth" };
        constexpr const char* ALPHA_MODE_NAMES[] = { "Off", "Cutoff", "Dither" };

        HairPassData::Params buildDefaultParams()
        {
            HairPassData::Params params{};
            params.baseColor[0] = 0.12f;
            params.baseColor[1] = 0.07f;
            params.baseColor[2] = 0.04f;
            params.baseColor[3] = 1.0f;
            params.debugMode = static_cast<uint32_t>(HairPassData::DebugMode::Flat);
            params.strandCount = 24.0f;
            params.lengthJitter = 0.4f;
            params.tipSoftness = 0.15f;
            params.alphaMode = static_cast<uint32_t>(HairPassData::AlphaMode::Dither);
            params.alphaCutoff = 0.5f;
            params.dithering = 1.0f;
            params.temporalDither = 1;
            params.hairColor2[0] = 0.62f;
            params.hairColor2[1] = 0.38f;
            params.hairColor2[2] = 0.16f;
            params.hairColor2[3] = 1.0f;
            params.flowAmount = 1.7f;
            params.normalBulge = 0.8f;
            params.depthIntensity = 0.01f;
            params.exportDepth = 1;
            params.hairBall = 1;
            params.ballRadius = 0.12f;
            params.ballCardScale = 0.22f;
            params.ballLengthJitter = 0.3f;
            params.ballSpinSpeed = 20.0f;
            return params;
        }
    }

    HairPassData::HairPassData()
        : mParams{ buildDefaultParams() }
    {
        reset();
        setupCamera();
    }

    HairPassData::Params HairPassData::getParams() const
    {
        const mat4f modelRowVector = scale(mMeshScale)
            * rotate(vec3f(1.0f, 0.0f, 0.0f), mMeshRotationDegrees.x * DEGREES_TO_RADIANS)
            * rotate(vec3f(0.0f, 1.0f, 0.0f), mMeshRotationDegrees.y * DEGREES_TO_RADIANS)
            * rotate(vec3f(0.0f, 0.0f, 1.0f), mMeshRotationDegrees.z * DEGREES_TO_RADIANS)
            * translate(mMeshPosition);

        const mat4f model = transpose(modelRowVector);

        Params params = mParams;
        params.model = model;
        params.normalMatrix = transpose(inverse(model));
        return params;
    }

    void HairPassData::setupCamera()
    {
        const float pitch = CAMERA_PITCH_DEGREES * DEGREES_TO_RADIANS;

        const vec3f target = vec3f(0.0f, 0.0f, 0.0f);
        const vec3f eye = target + CAMERA_DISTANCE * vec3f(0.0f, std::sin(pitch), -std::cos(pitch));

        const float aspect = static_cast<float>(IMAGE_WIDTH) / static_cast<float>(IMAGE_HEIGHT);

        setEyePosition(eye);
        setProjectionMatrix(perspectiveProjection(CAMERA_FOV_DEGREES * DEGREES_TO_RADIANS, aspect, CAMERA_NEAR_Z, CAMERA_FAR_Z), CAMERA_NEAR_Z, CAMERA_FAR_Z);
        setViewMatrix(lookAtLH(eye, target, vec3f(0.0f, 1.0f, 0.0f)));
        setRenderTargetSize(IMAGE_WIDTH, IMAGE_HEIGHT);
    }

    void HairPassData::imGUIRender()
    {
        ImGui::Begin("Hair Pass Data");

        imGUICommonParams();

        if (ImGui::CollapsingHeader("Mesh Transform", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloat3("Position", &mMeshPosition.x, 0.01f);
            ImGui::DragFloat3("Rotation (deg)", &mMeshRotationDegrees.x, 0.5f, -180.0f, 180.0f);
            ImGui::DragFloat3("Scale", &mMeshScale.x, 0.01f, 0.01f, 100.0f);
        }

        if (ImGui::CollapsingHeader("Hair Params", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::ColorEdit4("Base Color", mParams.baseColor);
            ImGui::Combo("Debug Mode", reinterpret_cast<int*>(&mParams.debugMode), DEBUG_MODE_NAMES, static_cast<int>(std::size(DEBUG_MODE_NAMES)));
            ImGui::DragFloat("Strand Count", &mParams.strandCount, 0.5f, 1.0f, 128.0f);
            ImGui::SliderFloat("Length Jitter", &mParams.lengthJitter, 0.0f, 1.0f);
            ImGui::SliderFloat("Tip Softness", &mParams.tipSoftness, 0.001f, 0.5f);
            ImGui::Combo("Alpha Mode", reinterpret_cast<int*>(&mParams.alphaMode), ALPHA_MODE_NAMES, static_cast<int>(std::size(ALPHA_MODE_NAMES)));
            ImGui::SliderFloat("Alpha Cutoff", &mParams.alphaCutoff, 0.0f, 1.0f);
            ImGui::SliderFloat("Dithering", &mParams.dithering, 0.0f, 1.0f);

            ImGui::Checkbox("Temporal Dither", reinterpret_cast<bool*>(&mParams.temporalDither));
            ImGui::ColorEdit4("Hair Color 2 (tip)", mParams.hairColor2);
            ImGui::SliderFloat("Flow Amount", &mParams.flowAmount, 0.0f, 2.0f);
            ImGui::SliderFloat("Normal Bulge", &mParams.normalBulge, 0.0f, 1.0f);

            ImGui::SliderFloat("Depth Intensity", &mParams.depthIntensity, 0.0f, 0.5f);
            ImGui::Checkbox("Export Depth", reinterpret_cast<bool*>(&mParams.exportDepth));
            ImGui::SliderInt("Instance Count", reinterpret_cast<int*>(&mInstanceCount), 1, 524288);
            ImGui::Checkbox("Hair Ball", reinterpret_cast<bool*>(&mParams.hairBall));
            ImGui::SliderFloat("Ball Radius", &mParams.ballRadius, 0.0f, 1.0f);
            ImGui::SliderFloat("Ball Card Scale", &mParams.ballCardScale, 0.05f, 1.0f);
            ImGui::SliderFloat("Ball Length Jitter", &mParams.ballLengthJitter, 0.0f, 1.0f);
            ImGui::SliderFloat("Ball Spin Speed (deg/s)", &mParams.ballSpinSpeed, -180.0f, 180.0f);
        }

        imGUISave();

        ImGui::End();
    }

    void HairPassData::reset()
    {
        mMeshPosition = vec3f(0.0f, 0.0f, 0.0f);
        mMeshRotationDegrees = vec3f(0.0f, 0.0f, 0.0f);
        mMeshScale = vec3f(3.0f, 3.0f, 3.0f);
        mInstanceCount = 65536;

        mParams = buildDefaultParams();
    }

    ResourceTable::Layout HairPass::buildResourceTableLayout()
    {
        ResourceTable::Layout layout{};
        layout.vkShaderStageFlagsVisibility = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        layout.ranges = {
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1 },
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1 }
        };
        return layout;
    }

    Pipeline HairPass::buildPipeline(const Device& device, const ShaderInput& shaderInput)
    {
        const VkShaderModule vkShaderModule = createShaderModule(device, "Shaders/Hair.spv");

        Pipeline::GraphicsCreateInfo createInfo{};

        createInfo.shaderStages = {
            { VK_SHADER_STAGE_VERTEX_BIT, vkShaderModule, "vertMain" },
            { VK_SHADER_STAGE_FRAGMENT_BIT, vkShaderModule, "fragMain" }
        };

        createInfo.vertexBindings = vertexInputBindings();
        createInfo.vertexAttributes = vertexInputAttributes();

        createInfo.vkPrimitiveTopology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        createInfo.vkPolygonMode = VK_POLYGON_MODE_FILL;
        createInfo.vkCullModeFlags = VK_CULL_MODE_NONE;
        createInfo.vkFrontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;

        createInfo.vkFormatsColorAttachment = { HairPassData::SCENE_COLOR_FORMAT };
        createInfo.colorBlendAttachments = { Pipeline::ColorBlendAttachment{} };
        createInfo.vkFormatDepthAttachment = HairPassData::SCENE_DEPTH_FORMAT;

        createInfo.depthTestEnable = true;
        createInfo.depthWriteEnable = true;
        createInfo.vkCompareOpDepth = VK_COMPARE_OP_LESS;

        createInfo.vkPipelineLayout = shaderInput.getPipelineLayout(device);

        Pipeline pipeline{ device, createInfo };

        vkDestroyShaderModule(device.get(), vkShaderModule, nullptr);
        return pipeline;
    }

    VkDescriptorSetLayout HairPass::createResourceTables(ResourceManager& resourceManager)
    {
        VkDescriptorSetLayout vkDescriptorSetLayout = VK_NULL_HANDLE;
        for (uint32_t frameIndex = 0; frameIndex < FRAMES_IN_FLIGHT; ++frameIndex)
        {
            const ResourceTable& resourceTable = resourceManager.createResourceTable(frameResourceID("ResourceTable_Hair_RenderPass", frameIndex), buildResourceTableLayout());
            vkDescriptorSetLayout = resourceTable.getDescriptorSetLayout();
        }
        return vkDescriptorSetLayout;
    }

    std::vector<VkPushConstantRange> HairPass::buildPushConstantRanges()
    {
        VkPushConstantRange range{};
        range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        range.offset = 0;
        range.size = sizeof(FrameConstants);
        return { range };
    }

    HairPass::HairPass(const Device& device, ResourceManager& resourceManager)
        : mPassData{}
        , mShaderInput{ ShaderInput::CreateInfo{ { createResourceTables(resourceManager) }, buildPushConstantRanges() } }
        , mPipeline{ buildPipeline(device, mShaderInput) }
        , mParamsAcquirePending{}
        , mMeshes{}
    {
        for (uint32_t frameIndex = 0; frameIndex < FRAMES_IN_FLIGHT; ++frameIndex)
        {
            createFrameResources(frameIndex, resourceManager);
        }
    }

    void HairPass::addRenderObject(const RenderObject& renderObject)
    {
        HEX_ASSERT(!renderObject.meshData.vertices.empty() && !renderObject.meshData.indices.empty(), "Mesh ", renderObject.name, " has no vertices or indices.");

        HairMesh mesh{};
        mesh.name = renderObject.name;
        mesh.vertexByteSize = renderObject.meshData.vertices.size() * sizeof(Vertex);
        mesh.indexByteSize = renderObject.meshData.indices.size() * sizeof(uint32_t);
        mesh.indexCount = static_cast<uint32_t>(renderObject.meshData.indices.size());
        mesh.meshData = &renderObject.meshData;
        mMeshes.push_back(std::move(mesh));
    }

    bool HairPass::needsCopyDataToGPU() const
    {
        if (mPassData.getIsDirty())
        {
            return true;
        }

        for (const HairMesh& mesh : mMeshes)
        {
            if (mesh.state == HairMesh::State::PendingCopy)
            {
                return true;
            }
        }

        return false;
    }

    void HairPass::copyDataToGPU(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager)
    {
        if (mPassData.getIsDirty())
        {
            mPassData.setIsDirty(false);

            const HairPassData::Params params = mPassData.getParams();

            for (uint32_t frameIndex = 0; frameIndex < FRAMES_IN_FLIGHT; ++frameIndex)
            {
                const std::string uploaderName = frameResourceID("Uploader_CB_HairParams_Hair_RenderPass", frameIndex);
                const std::string destinationName = frameResourceID("CB_HairParams_Hair_RenderPass", frameIndex);

                resourceManager.writeBuffer(uploaderName, &params, sizeof(params));
                context.copyBuffer(resourceManager.getBuffer(uploaderName), resourceManager.getBuffer(destinationName), sizeof(params));

                context.transitionBarrier(resourceManager.getBuffer(destinationName), ResourceStates::CopyDest, ResourceStates::GraphicsConstantBuffer, queueFamilies.copy, queueFamilies.graphics, sizeof(HairPassData::Params));
                mParamsAcquirePending[frameIndex] = true;
            }

        }

        for (HairMesh& mesh : mMeshes)
        {
            if (mesh.state != HairMesh::State::PendingCopy)
            {
                continue;
            }

            const std::string vertexBufferName = "VB_" + mesh.name + "_Hair_RenderPass";
            const std::string indexBufferName = "IB_" + mesh.name + "_Hair_RenderPass";
            const std::string vertexUploaderName = "Uploader_" + vertexBufferName;
            const std::string indexUploaderName = "Uploader_" + indexBufferName;

            resourceManager.createBuffer(vertexBufferName, ResourceManager::BufferCreateInfo{ mesh.vertexByteSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT }, MemoryHeap::ResourceCategory::MeshData);
            resourceManager.createBuffer(indexBufferName, ResourceManager::BufferCreateInfo{ mesh.indexByteSize, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT }, MemoryHeap::ResourceCategory::MeshData);
            resourceManager.createBuffer(vertexUploaderName, ResourceManager::BufferCreateInfo{ mesh.vertexByteSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT }, MemoryHeap::ResourceCategory::UploadData);
            resourceManager.createBuffer(indexUploaderName, ResourceManager::BufferCreateInfo{ mesh.indexByteSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT }, MemoryHeap::ResourceCategory::UploadData);

            resourceManager.writeBuffer(vertexUploaderName, mesh.meshData->vertices.data(), mesh.vertexByteSize);
            resourceManager.writeBuffer(indexUploaderName, mesh.meshData->indices.data(), mesh.indexByteSize);
            mesh.meshData = nullptr;

            context.copyBuffer(resourceManager.getBuffer(vertexUploaderName), resourceManager.getBuffer(vertexBufferName), mesh.vertexByteSize);
            context.copyBuffer(resourceManager.getBuffer(indexUploaderName), resourceManager.getBuffer(indexBufferName), mesh.indexByteSize);

            context.transitionBarrier(resourceManager.getBuffer(vertexBufferName), ResourceStates::CopyDest, ResourceStates::VertexBuffer, queueFamilies.copy, queueFamilies.graphics, mesh.vertexByteSize);
            context.transitionBarrier(resourceManager.getBuffer(indexBufferName), ResourceStates::CopyDest, ResourceStates::IndexBuffer, queueFamilies.copy, queueFamilies.graphics, mesh.indexByteSize);

            mesh.state = HairMesh::State::PendingAcquire;
        }
    }

    void HairPass::freeGPUUploadData(ResourceManager& resourceManager)
    {
        for (uint32_t frameIndex = 0; frameIndex < FRAMES_IN_FLIGHT; ++frameIndex)
        {
            resourceManager.releaseBuffer(frameResourceID("Uploader_CB_HairParams_Hair_RenderPass", frameIndex));
        }

        for (const HairMesh& mesh : mMeshes)
        {
            if (mesh.state != HairMesh::State::PendingCopy)
            {
                resourceManager.releaseBuffer("Uploader_VB_" + mesh.name + "_Hair_RenderPass");
                resourceManager.releaseBuffer("Uploader_IB_" + mesh.name + "_Hair_RenderPass");
            }
        }
    }

    void HairPass::preRender(CommandContext& context, const QueueFamilies& queueFamilies, ResourceManager& resourceManager, FrameConstants frame)
    {
        if (mParamsAcquirePending[frame.index])
        {
            const std::string destinationName = frameResourceID("CB_HairParams_Hair_RenderPass", frame.index);
            context.transitionBarrier(resourceManager.getBuffer(destinationName), ResourceStates::CopyDest, ResourceStates::GraphicsConstantBuffer, queueFamilies.copy, queueFamilies.graphics, sizeof(HairPassData::Params));
            mParamsAcquirePending[frame.index] = false;
        }

        for (HairMesh& mesh : mMeshes)
        {
            if (mesh.state != HairMesh::State::PendingAcquire)
            {
                continue;
            }

            context.transitionBarrier(resourceManager.getBuffer("VB_" + mesh.name + "_Hair_RenderPass"), ResourceStates::CopyDest, ResourceStates::VertexBuffer, queueFamilies.copy, queueFamilies.graphics, mesh.vertexByteSize);
            context.transitionBarrier(resourceManager.getBuffer("IB_" + mesh.name + "_Hair_RenderPass"), ResourceStates::CopyDest, ResourceStates::IndexBuffer, queueFamilies.copy, queueFamilies.graphics, mesh.indexByteSize);
            mesh.state = HairMesh::State::Ready;
        }

        const VkImage vkImageSceneColor = resourceManager.getImage(frameResourceID("RT_SceneColor_Hair_RenderPass", frame.index));
        context.transitionBarrier(vkImageSceneColor, ResourceStates::Undefined, ResourceStates::RenderTarget);

        const VkImage vkImageSceneDepth = resourceManager.getImage(frameResourceID("DS_SceneDepth_Hair_RenderPass", frame.index));
        context.transitionBarrier(vkImageSceneDepth, ResourceStates::Undefined, ResourceStates::DepthWrite, VK_IMAGE_ASPECT_DEPTH_BIT);
    }

    void HairPass::render(CommandContext& context, const ResourceManager& resourceManager, FrameConstants frame)
    {
        const std::string colorName = frameResourceID("RT_SceneColor_Hair_RenderPass", frame.index);
        const VkImageView vkImageViewColor = resourceManager.getImageView(colorName);
        const VkImageView vkImageViewDepth = resourceManager.getImageView(frameResourceID("DS_SceneDepth_Hair_RenderPass", frame.index));
        const VkExtent2D vkExtent2D = resourceManager.getExtent(colorName);

        const std::string passConstantsBufferName = frameResourceID("CB_CommonPassParams_Hair_RenderPass", frame.index);
        const PassConstants passConstants = mPassData.getPassConstants();
        resourceManager.writeBuffer(passConstantsBufferName, &passConstants, sizeof(passConstants));

        const std::string hairParamsBufferName = frameResourceID("CB_HairParams_Hair_RenderPass", frame.index);

        ResourceTable& resourceTable = resourceManager.getResourceTable(frameResourceID("ResourceTable_Hair_RenderPass", frame.index));
        resourceTable.setResource(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, resourceManager.getBuffer(passConstantsBufferName));
        resourceTable.setResource(1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, resourceManager.getBuffer(hairParamsBufferName));

        CommandContext::RenderingInfo renderingInfo{};
        renderingInfo.vkImageViewColor = vkImageViewColor;
        renderingInfo.vkImageViewDepth = vkImageViewDepth;
        renderingInfo.vkRect2DExtent = { { 0, 0 }, vkExtent2D };
        renderingInfo.clearColor = { 0.1f, 0.1f, 0.12f, 1.0f };
        renderingInfo.clearDepth = 1.0f;
        renderingInfo.clear = true;

        context.beginRendering(renderingInfo);

        context.setViewport(0.0f, 0.0f, static_cast<float>(vkExtent2D.width), static_cast<float>(vkExtent2D.height));
        context.setScissor(0, 0, vkExtent2D.width, vkExtent2D.height);

        context.bindPipeline(mPipeline);

        mShaderInput.setConstants(0, &frame, sizeof(frame));
        mShaderInput.setResourceTable(0, resourceTable);
        mShaderInput.finalize(context);

        for (const HairMesh& mesh : mMeshes)
        {
            if (mesh.state != HairMesh::State::Ready)
            {
                continue;
            }

            context.bindVertexBuffer(resourceManager.getBuffer("VB_" + mesh.name + "_Hair_RenderPass"));
            context.bindIndexBuffer(resourceManager.getBuffer("IB_" + mesh.name + "_Hair_RenderPass"));
            context.drawIndexed(mesh.indexCount, mPassData.getInstanceCount());
        }

        context.endRendering();
    }

    void HairPass::postRender(CommandContext& context, const QueueFamilies&, ResourceManager& resourceManager, FrameConstants frame)
    {
        const VkImage vkImageSceneColor = resourceManager.getImage(frameResourceID("RT_SceneColor_Hair_RenderPass", frame.index));
        context.transitionBarrier(vkImageSceneColor, ResourceStates::RenderTarget, ResourceStates::PixelShaderResource);
    }

    void HairPass::createFrameResources(const uint32_t frameIndex, ResourceManager& resourceManager)
    {
        const std::string colorName = frameResourceID("RT_SceneColor_Hair_RenderPass", frameIndex);

        resourceManager.createRenderTexture(
            colorName,
            HairPassData::IMAGE_WIDTH, HairPassData::IMAGE_HEIGHT,
            HairPassData::SCENE_COLOR_FORMAT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            MemoryHeap::ResourceCategory::RenderTargetData);

        resourceManager.createImageView(colorName, ResourceManager::ImageViewCreateInfo{}, colorName);

        const std::string depthName = frameResourceID("DS_SceneDepth_Hair_RenderPass", frameIndex);

        resourceManager.createDepthTexture(
            depthName,
            HairPassData::IMAGE_WIDTH, HairPassData::IMAGE_HEIGHT,
            HairPassData::SCENE_DEPTH_FORMAT,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
            MemoryHeap::ResourceCategory::RenderTargetData);

        resourceManager.createImageView(depthName, ResourceManager::ImageViewCreateInfo{}, depthName);

        resourceManager.createBuffer(
            frameResourceID("CB_CommonPassParams_Hair_RenderPass", frameIndex),
            ResourceManager::BufferCreateInfo{ sizeof(PassConstants), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT },
            MemoryHeap::ResourceCategory::UploadPersistentData);

        resourceManager.createBuffer(
            frameResourceID("CB_HairParams_Hair_RenderPass", frameIndex),
            ResourceManager::BufferCreateInfo{ sizeof(HairPassData::Params), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT },
            MemoryHeap::ResourceCategory::ConstantsData);

        resourceManager.createBuffer(
            frameResourceID("Uploader_CB_HairParams_Hair_RenderPass", frameIndex),
            ResourceManager::BufferCreateInfo{ sizeof(HairPassData::Params), VK_BUFFER_USAGE_TRANSFER_SRC_BIT },
            MemoryHeap::ResourceCategory::UploadData);
    }
}
