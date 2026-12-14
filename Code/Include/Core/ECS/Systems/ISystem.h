#pragma once

class Window;
class Scene;
class World;

struct FrameContext
{
    Window* window;
    Scene* scene;
};

class ISystem
{
public:
    virtual ~ISystem() = default;
    virtual void Update(World* world, FrameContext* ctx) = 0;
};
