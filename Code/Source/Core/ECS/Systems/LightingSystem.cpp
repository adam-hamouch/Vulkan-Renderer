#include "Core/ECS/Systems/LightingSystem.h"
#include "Core/Scene.h"
#include "Core/ECS/Components/DirectionalLightComponent.h"

void LightingSystem::Update(World* world, FrameContext* ctx)
{
    world->Each<DirectionalLightComponent, TransformComponent>([&](Entity, DirectionalLightComponent& directionalLight, TransformComponent& transformComponent)
    {
        DirectionalLight dirLight;
        dirLight.color = directionalLight.color;
        dirLight.intensity = directionalLight.intensity;
        
        Vector3D direction = {0.0f, 0.0f, -1.0f};

        dirLight.direction = transformComponent.rotation.Rotate(direction);
        
        ctx->scene->renderList.directionalLights.push_back(dirLight);
    });
}
