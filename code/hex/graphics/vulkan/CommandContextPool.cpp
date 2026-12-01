#include "CommandContextPool.h"

#include "Device.h"

namespace graphics
{
    CommandContextPool::CommandContextPool(const Device& device, const CommandContext::CreateInfo& createInfo, const uint32_t frameCount)
        : mDevice{ device }
        , mCreateInfo{ createInfo }
        , mFrames(frameCount)
    {
    }

    CommandContext& CommandContextPool::requestContext(const uint32_t frameIndex)
    {
        FrameContexts& frame = mFrames[frameIndex];
        if (frame.used == frame.contexts.size())
        {
            frame.contexts.emplace_back(mDevice, mCreateInfo);
        }

        return frame.contexts[frame.used++];
    }

    void CommandContextPool::reset(const uint32_t frameIndex)
    {
        mFrames[frameIndex].used = 0;
    }
}
