#include "Engine.h"

#include "graphics/Renderer.h"

#include "GeometryGenerator.h"

namespace engine
{
    uint64_t Engine::msFrameNumber = 0;

    Engine::Engine(platform::Window& mainWindow)
        : mWindow{ mainWindow }
        , mInputs{ mWindow.get() }
        , mHairCardMesh{}
        , mRenderer{ nullptr }
    {
        mRenderer = new graphics::Renderer(mWindow);

        GeometryGenerator geometryGenerator;
        const GeometryGenerator::MeshData card = geometryGenerator.createGrid(0.4f, 2.0f, 2, 16);

        mHairCardMesh.vertices.reserve(card.vertices.size());
        for (const GeometryGenerator::Vertex& cardVertex : card.vertices)
        {
            graphics::Vertex vertex{};
            vertex.position[0] = cardVertex.position.x;
            vertex.position[1] = cardVertex.position.y;
            vertex.position[2] = cardVertex.position.z;
            vertex.normal[0] = cardVertex.normal.x;
            vertex.normal[1] = cardVertex.normal.y;
            vertex.normal[2] = cardVertex.normal.z;
            vertex.tangent[0] = cardVertex.tangentU.x;
            vertex.tangent[1] = cardVertex.tangentU.y;
            vertex.tangent[2] = cardVertex.tangentU.z;
            vertex.uv[0] = cardVertex.textureCoord.x;
            vertex.uv[1] = cardVertex.textureCoord.y;
            mHairCardMesh.vertices.push_back(vertex);
        }
        mHairCardMesh.indices = card.indices32;

        mRenderer->addRenderObject({ "HairCard", graphics::RenderPassType::Hair, mHairCardMesh });
    }

    Engine::~Engine()
    {
        delete mRenderer;
    }

    void Engine::run()
    {
        graphics::FrameConstants frame;

        while (!mInputs.isPressed(hex::Inputs::Digital::Key_escape) && mWindow.pollEvents())
        {
            frame.deltaTime = mFrameTimer.restart();
            frame.totalTime = mFrameTimer.total();
            frame.width = mWindow.getDescription().width;
            frame.height = mWindow.getDescription().height;
            // frame.index = 0; // filled by renderer
            frame.frameNumber = msFrameNumber;

            mInputs.update(frame.deltaTime);

            if (mWindow.didResize() && (mWindow.getDescription().width != 0 && mWindow.getDescription().height != 0))
            {
                mRenderer->resize(mWindow.getDescription().width, mWindow.getDescription().height);
            }
            else
            {
                static double accumulator = 0.0;
                constexpr double fixedTimeStep = 1.0 / 60.0;
                accumulator += static_cast<double>(frame.deltaTime);

                while (accumulator >= fixedTimeStep)
                {
                    accumulator -= fixedTimeStep;
                    mRenderer->update(fixedTimeStep);
                }

                mRenderer->render(frame);

                ++msFrameNumber;

                calculateFPS(frame.deltaTime);
            }
        }
    }

    void Engine::calculateFPS(const float deltaTime)
    {
        static float fpsTimer = 0.0f;
        static unsigned int frameCount = 0;

        ++frameCount;
        fpsTimer += deltaTime;

        if (fpsTimer >= 1.0f)
        {
            const unsigned int fps = frameCount;
            const float msPerFrame = 1000.0f / static_cast<float>(std::max<unsigned int>(fps, 1u));

            const std::string fpsString = " | FPS " + std::to_string(fps) +
                " (" + std::to_string(msPerFrame) + "ms)";

            mWindow.appendWindowText(fpsString);

            fpsTimer = 0.0f;
            frameCount = 0;
        }
    }
}
