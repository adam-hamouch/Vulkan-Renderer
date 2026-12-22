#include "Core/ECS/Systems/TransformSystem.h"
#include <chrono>
#include "Core/ECS/Entity.h"

void TransformSystem::Update(World* world, FrameContext* ctx)
{
    world->Each<TransformComponent>([&](Entity, TransformComponent& transform)
    {
        transform.localMatrix = Mat4::SetTranslation(transform.position)
                                  * Mat4::FromQuaternion(transform.rotation)
                                  * Mat4::SetScale(transform.scale);
        
        transform.modelMatrix = transform.localMatrix; 
    });
}
