#include "Core/Scene.h"

#include "Core/ECS/Systems/ISystem.h"
#include "LowRenderer/Renderer.h"
#include "RHI/IMesh.h"
#include "RHI/IMaterial.h"
#include "Resources/ResourcesManager.h"

#include <chrono>

#include "Core/ECS/Components/CameraComponent.h"
#include "Core/ECS/Components/MaterialComponent.h"
#include "Core/ECS/Components/MeshComponent.h"
#include "Core/ECS/Components/TransformComponent.h"

void Scene::Load(Renderer& renderer)
{
    renderList = RenderList();
    
    TransformComponent transform;                                                                                                                                                                                 
    transform.position = {2.f, 2.f, 2.f};                                                                                                                                                                         
    transform.rotation = Quaternion::FromAxisAngle({0,0,1}, DegToRad(135.f))                                                                                                                                      
               * Quaternion::FromAxisAngle({1,0,0}, DegToRad(54.7356f));
    
    Entity camera = world.Create();
    world.Add<TransformComponent>(camera, transform);
    world.Add<CameraComponent>(camera, CameraComponent{});
    
    std::shared_ptr<ITexture> texture = renderer.GetResourcesManager()->Load<ITexture>("../../Ressources/Textures/viking_room.png");

    std::shared_ptr<IMaterial> material = renderer.GetResourcesManager()->Load<IMaterial, MaterialDesc>("VikingMaterial", {texture, nullptr, renderer.GetSampler(), renderer.GetPipeline(), renderer.GetUniformBuffers()});
    
    std::shared_ptr<IMesh> mesh = renderer.GetResourcesManager()->Load<IMesh>("../../Ressources/Models/viking_room.obj");
    
    Entity viking = world.Create();
    world.Add<TransformComponent>(viking, TransformComponent());
    world.Add<MaterialComponent>(viking, {material});
    world.Add<MeshComponent>(viking, {mesh});
}

void Scene::Update(std::vector<std::unique_ptr<ISystem>>& systems, Window& window)
{
    renderList.draws.clear();
    
    FrameContext ctx{&window, this};
    
    for (auto& system : systems)
        system->Update(&world, &ctx);
}

void Scene::Unload(Renderer& renderer)
{
    renderList.draws.clear();
    world.Clear();
}
