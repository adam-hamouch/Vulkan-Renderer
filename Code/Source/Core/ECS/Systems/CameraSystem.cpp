#include "Core/ECS/Systems/CameraSystem.h"

#include <algorithm>
#include <cmath>

#include "Core/Window/Window.h"
#include "Core/ECS/Entity.h"
#include "imgui.h"

void CameraSystem::Update(World* world, FrameContext* ctx)
{
    world->Each<CameraComponent, TransformComponent>([&](Entity, CameraComponent& camera, TransformComponent& transform)
    {
        if (ImGui::IsKeyDown(ImGuiKey::ImGuiKey_Z))
        {
            transform.position += camera.forward * camera.speed * ImGui::GetTime();
        }
        
        if (ImGui::IsKeyDown(ImGuiKey::ImGuiKey_Q))
        {
            transform.position -= camera.right * camera.speed * ImGui::GetTime();
        }
        
        if (ImGui::IsKeyDown(ImGuiKey::ImGuiKey_S))
        {
            transform.position -= camera.forward * camera.speed * ImGui::GetTime();
        }
        
        if (ImGui::IsKeyDown(ImGuiKey::ImGuiKey_D))
        {
            transform.position += camera.right * camera.speed * ImGui::GetTime();
        }
        
        if (ImGui::IsKeyDown(ImGuiKey::ImGuiKey_Space))
        {
            transform.position += camera.up * camera.upSpeed * ImGui::GetTime();
        }
        
        if (ImGui::IsKeyDown(ImGuiKey::ImGuiKey_LeftShift))
        {
            transform.position -= camera.up * camera.upSpeed * ImGui::GetTime();
        }
       
        RotateCamera(&camera, &transform);
        
        SetViewMatrix(&camera, transform);
        SetProjectionMatrix(ctx->window, &camera);
    });
}

void CameraSystem::SetProjectionMatrix(Window* window, CameraComponent* camera)
{
    Mat4 projection{
        1.f / ((window->GetWidth() / (float) window->GetHeight()) * tanf(camera->fovY / 2.f)), 0.f, 0.f, 0.f,
        0.f, 1.f / (tanf(camera->fovY / 2.f)), 0.f, 0.f,
        0.f, 0.f, camera->farPlane / (camera->nearPlane - camera->farPlane), (camera->nearPlane * camera->farPlane) / (camera->nearPlane - camera->farPlane),
        0.f, 0.f, -1.f, 0.f
        };

    camera->projectionMatrix = projection;
}

void CameraSystem::RotateCamera(CameraComponent* camera, TransformComponent* transform)
{
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right))
        return;
    
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
    {
        Vector3D f = transform->rotation.Rotate({ 0.f, 0.f, -1.f });
        camera->yaw   = atan2f(-f.x, f.y);
        camera->pitch = asinf(std::clamp(f.z, -1.f, 1.f));
    }

    ImVec2 delta = ImGui::GetIO().MouseDelta;

    camera->yaw   -= delta.x * camera->sensitivity;
    camera->pitch -= delta.y * camera->sensitivity;
    camera->pitch  = std::clamp(camera->pitch, DegToRad(-89.f), DegToRad(89.f));
    
    Quaternion qYaw   = Quaternion::FromAxisAngle({ 0.f, 0.f, 1.f }, camera->yaw);
    Quaternion qPitch = Quaternion::FromAxisAngle({ 1.f, 0.f, 0.f }, DegToRad(90.f) + camera->pitch);
    
    transform->rotation = qYaw * qPitch;
}

void CameraSystem::SetViewMatrix(CameraComponent* camera, const TransformComponent& transform)
{
    Quaternion q{ transform.rotation };
    
    camera->forward = q.Rotate({ 0.f, 0.f, -1.0});
    camera->right   = q.Rotate({ 1.f, 0.f,  0.f });
    camera->up      = q.Rotate({ 0.f, 1.f,  0.f });  
    
    const Vector3D& eye = transform.position;

    camera->viewMatrix = {
        camera->right.x,    camera->right.y,    camera->right.z,    -camera->right.DotProduct(eye),
        camera->up.x,       camera->up.y,       camera->up.z,       -camera->up.DotProduct(eye),
        -camera->forward.x, -camera->forward.y, -camera->forward.z,  camera->forward.DotProduct(eye),
        0.0f, 0.0f, 0.0f, 1.0f
    };
}
