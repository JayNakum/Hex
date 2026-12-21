#pragma once

#include "core/common.h"

#include "graphics/Mesh.h"

#include "platform/Window.h"
#include "platform/Inputs.h"
#include "Timer.h"

namespace graphics
{
    class Renderer;
}

namespace engine
{
    class Engine
    {
    public:
        Engine(platform::Window& mainWindow);
        ~Engine();

        inline static uint64_t getFrameNumber() { return msFrameNumber; }

        void run();

    private:
        void calculateFPS(const float deltaTime);

    private:
        platform::Window& mWindow;
        platform::Inputs mInputs;
        graphics::MeshData mHairCardMesh;
        graphics::Renderer* mRenderer;

        static uint64_t msFrameNumber;
        Timer mFrameTimer;
    };
}
