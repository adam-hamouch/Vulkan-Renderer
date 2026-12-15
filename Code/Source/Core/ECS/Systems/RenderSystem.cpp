#include "Core/ECS/Systems/RenderSystem.h"

#include "Core/ECS/Entity.h"
#include "Core/ECS/Components/CameraComponent.h"
#include "Core/ECS/Components/MaterialComponent.h"
#include "Core/ECS/Components/MeshComponent.h"
#include "Core/ECS/Components/TransformComponent.h"
#include "Core/Scene.h"

void RenderSystem::Update(World* world, FrameContext* ctx)
{
    world->Each<CameraComponent>([&](Entity, CameraComponent& camera)                                                                                                                                 
     {                                                                                                                                                                                                 
         ctx->scene->renderList.view       = camera.viewMatrix;                                                                                                                                                    
         ctx->scene->renderList.projection = camera.projectionMatrix;                                                                                                                                              
     });      
    
    world->Each<MeshComponent, MaterialComponent, TransformComponent>([&](Entity, MeshComponent& meshComponent, MaterialComponent& materialComponent, TransformComponent& transform)
    {
        ctx->scene->renderList.draws.push_back({meshComponent.mesh.get(), materialComponent.material.get(), transform.modelMatrix});
    });
}
