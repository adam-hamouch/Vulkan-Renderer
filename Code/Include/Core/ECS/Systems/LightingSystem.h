#pragma once
#include "ISystem.h"
#include "Core/ECS/World.h"

class LightingSystem : public ISystem
{
public:
    void Update(World* world, FrameContext* ctx);
};
