#include "Core/SceneGraph/SceneGraph.h"

#include "Core/ECS/Components/HierarchyComponent.h"
#include "Core/ECS/Components/TransformComponent.h"

void SceneGraph::Update()
{
    MultiplyMatrix(Root);
}

void SceneGraph::MultiplyMatrix(Entity parent)
{
    if (!world->Has<HierarchyComponent>(parent))
        return; 

    Mat4 parentWorld = world->Has<TransformComponent>(parent)
                     ? world->Get<TransformComponent>(parent).modelMatrix
                     : Mat4::Identity();

    for (auto child : world->Get<HierarchyComponent>(parent).children)
    {
        if (world->Has<TransformComponent>(child))
        {
            TransformComponent& transform = world->Get<TransformComponent>(child);
            transform.modelMatrix = parentWorld * transform.localMatrix;
        }

        MultiplyMatrix(child);
    }
}

void SceneGraph::AddChild(Entity parent, Entity child)
{
    if (world->Has<HierarchyComponent>(parent))
    {
        HierarchyComponent& hierarchyComponent = world->Get<HierarchyComponent>(parent);
        
        if (std::ranges::find(hierarchyComponent.children, child) == hierarchyComponent.children.end())
            hierarchyComponent.children.push_back(child);
    }
    else
    {
        HierarchyComponent hierarchyComponent{};
        hierarchyComponent.children.push_back(child);
        world->Add<HierarchyComponent>(parent, hierarchyComponent);
    }
    
    if (world->Has<HierarchyComponent>(child))
    {
        world->Get<HierarchyComponent>(child).parent = parent;
    }
    else
    {
        HierarchyComponent hierarchyComponent{parent};
        world->Add<HierarchyComponent>(child, hierarchyComponent);
    }
}
