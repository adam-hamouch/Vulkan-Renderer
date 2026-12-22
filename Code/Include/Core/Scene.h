#pragma once

#include <memory>
#include <vector>
#include "ECS/World.h"
#include "maths/includes/Math.h"
#include "SceneGraph/SceneGraph.h"

class Renderer;
class Window;
class IMesh;
class IMaterial;
class ITexture;
class ISystem;


// deplacer dans un fichier a part
struct DrawItem {
    IMesh*    mesh;      
    IMaterial* material;  
    Mat4      world;     
};

struct DirectionalLight
{
    Vector3D color;                                                                                                                                                                                   
    float    intensity;                                                                                                                                                                               
    Vector3D direction;                                                                                                                                                                               
    float    padding;  
};
static_assert(sizeof(DirectionalLight) == 32); // doit correspondre au std140 des shaders

struct RenderList {
    std::vector<DrawItem> draws;
    std::vector<DirectionalLight> directionalLights;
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
    
    World* world;
    SceneGraph* Graph;
};
