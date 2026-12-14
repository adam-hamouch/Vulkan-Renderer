#pragma once
#include "ISystem.h"
#include "Core/ECS/World.h"
#include "Core/ECS/Components/TransformComponent.h"

class TransformSystem : public ISystem
{
public:
    void Update(World* world, FrameContext* ctx) override;
};
