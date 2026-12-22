#pragma once
#include <vector>

#include "Core/ECS/Entity.h"

struct HierarchyComponent
{
public:
    Entity parent;
    std::vector<Entity> children;
};
