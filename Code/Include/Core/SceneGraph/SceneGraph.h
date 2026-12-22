#pragma once
#include "Core/ECS/World.h"
#include "Core/ECS/Components/TransformComponent.h"

class SceneGraph
{
public:
    SceneGraph(World* _world)
    {
        world = _world;
        Root = world->Create();
        world->Add(Root, TransformComponent{});
    }

    void Update();
    void MultiplyMatrix(Entity parent);
    
    void AddChild(Entity parent, Entity child);
    
    Entity GetRoot()
    {
        return Root;
    }
    
private :
    Entity Root;
    World* world;
};
