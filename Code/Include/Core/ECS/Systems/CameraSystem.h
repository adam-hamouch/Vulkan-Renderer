#pragma once
#include "ISystem.h"
#include "Core/ECS/World.h"
#include "Core/ECS/Components/CameraComponent.h"
#include "Core/ECS/Components/TransformComponent.h"

class CameraSystem : public ISystem
{
public:
    void Update(World* world, FrameContext* ctx) override;
    
private :
    void SetViewMatrix(CameraComponent* camera, const TransformComponent& transform);
    void SetProjectionMatrix(Window* window, CameraComponent* camera);
    void RotateCamera(CameraComponent* camera, TransformComponent* transform);
};
