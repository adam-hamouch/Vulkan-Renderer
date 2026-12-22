#include "Core/ECS/Systems/SceneGraphSystem.h"

#include "Core/Scene.h"
#include "Core/SceneGraph/SceneGraph.h"

void SceneGraphSystem::Update(World* world, FrameContext* ctx)
{
    if (ctx->scene && ctx->scene->Graph)
        ctx->scene->Graph->Update();
}
