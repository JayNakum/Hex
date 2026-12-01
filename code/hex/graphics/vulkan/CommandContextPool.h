#pragma once

#include <deque>
#include <vector>

#include "vkCommon.h"

#include "CommandContext.h"

namespace graphics
{
    class Device;

    class CommandContextPool
    {
    public:
        CommandContextPool(const Device& device, const CommandContext::CreateInfo& createInfo, const uint32_t frameCount);
        ~CommandContextPool() = default;

        CommandContextPool(const CommandContextPool&) = delete;
        CommandContextPool& operator=(const CommandContextPool&) = delete;

        CommandContext& requestContext(const uint32_t frameIndex);
        void reset(const uint32_t frameIndex);

    private:
        struct FrameContexts
        {
            std::deque<CommandContext> contexts;
            size_t used = 0;
        };

    private:
        const Device& mDevice;
        CommandContext::CreateInfo mCreateInfo;

        std::vector<FrameContexts> mFrames;
    };
}
