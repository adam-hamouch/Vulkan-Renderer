#pragma once
#include "maths/includes/Math.h"

struct TransformComponent
{
public:
    
    Vector3D position{ 0.f, 0.f, 0.f };
    Quaternion rotation{ 0.f, 0.f, 0.f, 1.f }; 
    Vector3D scale{ 1.f, 1.f, 1.f };
    
    Mat4 modelMatrix = Mat4::Identity();
    Mat4 localMatrix = Mat4::Identity();
};
