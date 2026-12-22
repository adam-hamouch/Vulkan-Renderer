#pragma once

#include "maths/includes/Math.h"

struct UniformBufferObject
{
    GpuMat4 view;
    GpuMat4 proj;
    DirectionalLight directionalLight;
    //std::array<DirectionalLight, 16> directionalLights;
    //int dirLightCount;
};
