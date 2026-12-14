#pragma once

#include "Core/Window/Window.h"
#include "Core/Scene.h"
#include "Core/ECS/Systems/CameraSystem.h"
#include "Core/ECS/Systems/ISystem.h"
#include "Core/ECS/Systems/RenderSystem.h"
#include "Core/ECS/Systems/TransformSystem.h"
#include "LowRenderer/Renderer.h"
#include "RHI/VulkanUtils.h"

class Application
{
public:
    void run()
    {
        window.Create("Vulkan Renderer", WIDTH, HEIGHT);
        renderer.Init(window);
        
        systems.push_back(std::make_unique<TransformSystem>());
        systems.push_back(std::make_unique<CameraSystem>());
        systems.push_back(std::make_unique<RenderSystem>());
        
        scene.Load(renderer);

        while (!window.ShouldClose())
        {
            window.PollEvents();

            if (window.WasResized())
            {
                window.ResetResized();
                renderer.Resize(window);
            }

            scene.Update(systems, window);
            renderer.Draw(window, scene);
        }

        renderer.WaitIdle();
        scene.Unload(renderer);
        renderer.Destroy();
        window.Destroy();
    }

private:
    Window   window;
    Renderer renderer;
    Scene    scene;
    
    std::vector<std::unique_ptr<ISystem>> systems;
};
