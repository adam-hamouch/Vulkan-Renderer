#include "Core/ECS/Systems/CameraSystem.h"
#include "Core/Window/Window.h"
#include "Core/ECS/Entity.h"

void CameraSystem::Update(World* world, FrameContext* ctx)
{
    world->Each<CameraComponent, TransformComponent>([&](Entity, CameraComponent& camera, TransformComponent& transform)
    {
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

static Vector3D Rotate(const Quaternion& q, const Vector3D& v)
{
    Vector3D qv{ q.x, q.y, q.z };
    Vector3D t = Vector3D::CrossProduct(qv, v) * 2.f;
    return v + t * q.w + Vector3D::CrossProduct(qv, t);
}

void CameraSystem::SetViewMatrix(CameraComponent* camera, const TransformComponent& transform)
{
    Quaternion q{ transform.rotation };
    
    camera->forward = Rotate(q, { 0.f, 0.f, -1.f });
    camera->right   = Rotate(q, { 1.f, 0.f,  0.f });
    camera->up      = Rotate(q, { 0.f, 1.f,  0.f });
    
    const Vector3D& eye = transform.position;

    camera->viewMatrix = {
        camera->right.x,    camera->right.y,    camera->right.z,    -camera->right.DotProduct(eye),
        camera->up.x,       camera->up.y,       camera->up.z,       -camera->up.DotProduct(eye),
        -camera->forward.x, -camera->forward.y, -camera->forward.z,  camera->forward.DotProduct(eye),
        0.0f, 0.0f, 0.0f, 1.0f
    };
}
