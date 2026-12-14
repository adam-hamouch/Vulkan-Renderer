#pragma once

#include "maths/includes/Math.h"

struct CameraComponent
{
    Vector3D forward;
    Vector3D right;
    Vector3D up;
    
    float fovY = DegToRad(45.0f);
    float nearPlane = 0.1f;
    float farPlane = 10.0f;
    
    Mat4 GetViewMatrix() const { return viewMatrix; }
    Mat4 GetProjectionMatrix() const { return projectionMatrix; }
    
    Mat4 viewMatrix = Mat4::Identity();
    Mat4 projectionMatrix = Mat4::Identity();
};
