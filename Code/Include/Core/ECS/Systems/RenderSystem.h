#pragma once
#include "ISystem.h"
#include "Core/ECS/World.h"

class RenderSystem : public ISystem
{
public:
    void Update(World* world, FrameContext* ctx) override;
};
