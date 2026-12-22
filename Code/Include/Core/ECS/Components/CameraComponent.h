#pragma once

#include "maths/includes/Math.h"

struct CameraComponent
{
    Vector3D forward{ 0.f, 0.f, -1.f };
    Vector3D right{ 1.f, 0.f,  0.f };
    Vector3D up{ 0.f, 1.f,  0.f };   
    
    float fovY = DegToRad(45.0f);
    float nearPlane = 0.1f;
    float farPlane = 1000.0f;
    
    Mat4 GetViewMatrix() const { return viewMatrix; }
    Mat4 GetProjectionMatrix() const { return projectionMatrix; }
    
    Mat4 viewMatrix = Mat4::Identity();
    Mat4 projectionMatrix = Mat4::Identity();
    
    float speed = 0.01f;
    float upSpeed = 0.001f;

    // Mouse look: radians per pixel of mouse movement (not scaled by time)
    float sensitivity = 0.002f;

    // FPS angles, in radians. yaw: around world Y, pitch: around the camera's local X.
    // transform.rotation stays the single source of truth; these are resynced from it
    // each time a mouse-look drag starts.
    float yaw = 0.f;
    float pitch = 0.f;
};
