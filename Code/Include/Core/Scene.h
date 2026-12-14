#pragma once

#include <memory>
#include <vector>
#include "ECS/World.h"
#include "maths/includes/Math.h"

class Renderer;
class Window;
class IMesh;
class IMaterial;
class ITexture;
class ISystem;

struct DrawItem {
    IMesh*    mesh;      
    IMaterial* material;  
    Mat4      world;     
};

struct RenderList {
    std::vector<DrawItem> draws;
    Mat4 view;
    Mat4 projection;
};


class Scene
{
public:
    void Load(Renderer& renderer);
    void Update(std::vector<std::unique_ptr<ISystem>>& systems, Window& window);
    void Unload(Renderer& renderer);
    
    RenderList renderList;
    
    World world;
};
